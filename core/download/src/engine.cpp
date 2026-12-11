#include <zeyqen/download/engine.h>

#include <winsock2.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <zeyqen/common/interval_set.h>
#include <zeyqen/download/filename.h>
#include <zeyqen/download/resource_probe.h>
#include <zeyqen/download/sha256.h>
#include <zeyqen/http/chunked_decoder.h>
#include <zeyqen/http/parser.h>
#include <zeyqen/http/url.h>
#include <zeyqen/journal/journal_codec.h>
#include <zeyqen/journal/journal_file.h>
#include <zeyqen/journal/queue_metadata.h>
#include <zeyqen/journal/recovery.h>
#include <zeyqen/network/dns_resolver.h>
#include <zeyqen/network/socket_connection.h>
#include <zeyqen/network/winsock_runtime.h>
#include <zeyqen/platform/completion_port.h>
#include <zeyqen/platform/utf.h>
#include <zeyqen/planner/planner.h>
#include <zeyqen/storage/placement.h>
#include <zeyqen/storage/volume_probe.h>
#include <zeyqen/tls/tls_session.h>
#include <zeyqen/writer/durability_executor.h>
#include <zeyqen/writer/positional_writer.h>

namespace zeyqen::download {
namespace {

using zeyqen::common::IntervalSet;
using zeyqen::journal::BasenamePayload;
using zeyqen::journal::IdentityPayload;
using zeyqen::journal::JournalHeader;
using zeyqen::journal::JournalRecord;
using zeyqen::journal::JournalScan;
using zeyqen::journal::JournalWriter;
using zeyqen::journal::QueueMetadata;
using zeyqen::journal::RecordKind;
using zeyqen::journal::VerifiedPayload;

constexpr std::uint32_t kDefaultConnections = 8;
constexpr std::size_t kReadBuffer = 64 * 1024;
constexpr DWORD kCheckpointIntervalMs = 500;
constexpr int kMaxRetries = 5;

enum class DurableState : std::uint32_t { running = 0, paused = 1, cancelled = 2 };

class SpeedLimiter {
public:
    explicit SpeedLimiter(std::uint64_t bytes_per_second) : rate_(bytes_per_second) {}

    void consume(std::uint64_t bytes)
    {
        if (rate_ == 0 || bytes == 0) return;
        std::lock_guard lock(mutex_);
        const auto now = std::chrono::steady_clock::now();
        if (!started_) {
            started_ = true;
            start_ = now;
            sent_ = 0;
        }
        sent_ += bytes;
        const auto target =
            start_ + std::chrono::microseconds(static_cast<long long>(sent_ * 1000000 / rate_));
        if (target > now) std::this_thread::sleep_for(target - now);
    }

private:
    std::uint64_t rate_ = 0;
    std::mutex mutex_;
    bool started_ = false;
    std::chrono::steady_clock::time_point start_{};
    std::uint64_t sent_ = 0;
};

struct ProgressState {
    std::mutex mutex;
    std::vector<IntervalSet> intervals; // relative to each block start
    std::vector<std::uint64_t> frontier; // contiguous prefix per block
    std::vector<std::uint64_t> block_starts;
    std::vector<std::uint64_t> block_lengths;
    std::atomic<std::uint64_t> frontier_total{0};
    std::atomic<std::uint64_t> received{0};

    void note(std::uint32_t block, std::uint64_t begin, std::uint64_t end)
    {
        std::lock_guard lock(mutex);
        const std::uint64_t start = block_starts[block];
        intervals[block].add(begin - start, end - start);
        const std::uint64_t prefix =
            std::min<std::uint64_t>(intervals[block].first_missing(block_lengths[block]),
                                    block_lengths[block]);
        std::uint64_t total = 0;
        frontier[block] = prefix;
        for (const std::uint64_t value : frontier) total += value;
        frontier_total.store(total);
        received.fetch_add(end - begin);
    }

    [[nodiscard]] std::uint64_t frontier_of(std::uint32_t block)
    {
        std::lock_guard lock(mutex);
        return frontier[block];
    }
};

struct Session {
    http::Url url;
    network::Endpoint endpoint;
    std::wstring destination_directory;
    std::string preferred_name;
    DownloadPaths paths;
    JobOptions options;
    JobControl* control = nullptr;
    const StatusObserver* observer = nullptr;

    std::uint64_t total_size = 0;
    bool total_known = false;
    bool ranged = false;
    std::string etag;
    std::string last_modified;
    std::string content_type;

    planner::DownloadPlan plan;
    ProgressState progress;

    zeyqen::platform::CompletionPort* writer_port = nullptr;
    zeyqen::writer::PositionalWriter writer;
    std::mutex writer_mutex;

    JournalWriter journal;
    std::mutex journal_mutex;
    std::uint64_t next_sequence = 1;
    std::vector<std::uint64_t> durable_prefix;

    std::unique_ptr<SpeedLimiter> limiter = std::make_unique<SpeedLimiter>(0);
    std::atomic<bool> failed{false};
    std::atomic<DWORD> failure{ERROR_SUCCESS};
    std::mutex message_mutex;
    std::string message;

    void set_failure(DWORD error, std::string text)
    {
        DWORD expected = ERROR_SUCCESS;
        if (failure.compare_exchange_strong(expected, error)) {
            std::lock_guard lock(message_mutex);
            message = std::move(text);
        }
        failed.store(true);
    }
};

DWORD write_bytes(Session& session, std::uint32_t block, std::uint64_t offset,
                  std::span<const std::byte> data)
{
    std::lock_guard lock(session.writer_mutex);
    const DWORD error = session.writer.write(offset, data);
    if (error == ERROR_SUCCESS) session.progress.note(block, offset, offset + data.size());
    return error;
}

DWORD append_record(Session& session, RecordKind kind, std::uint32_t block,
                    std::uint64_t durable_prefix, std::vector<std::byte> payload)
{
    JournalRecord record;
    record.sequence = session.next_sequence;
    record.block_index = block;
    record.durable_prefix = durable_prefix;
    record.kind = kind;
    record.payload = std::move(payload);
    const DWORD error = session.journal.append(record);
    if (error == ERROR_SUCCESS) ++session.next_sequence;
    return error;
}

DWORD append_and_flush(Session& session, RecordKind kind, std::uint32_t block,
                       std::uint64_t durable_prefix, std::vector<std::byte> payload)
{
    std::lock_guard lock(session.journal_mutex);
    DWORD error = append_record(session, kind, block, durable_prefix, std::move(payload));
    if (error == ERROR_SUCCESS) error = session.journal.flush();
    return error;
}

DWORD checkpoint(Session& session)
{
    std::lock_guard write_lock(session.writer_mutex);
    std::vector<std::uint64_t> frontiers;
    {
        std::lock_guard lock(session.progress.mutex);
        frontiers = session.progress.frontier;
    }
    DWORD error = session.writer.flush();
    if (error != ERROR_SUCCESS) return error;

    std::lock_guard journal_lock(session.journal_mutex);
    for (std::uint32_t block = 0; block < frontiers.size(); ++block) {
        if (frontiers[block] == session.durable_prefix[block]) continue;
        error = append_record(session, RecordKind::progress, block, frontiers[block], {});
        if (error != ERROR_SUCCESS) return error;
    }
    error = session.journal.flush();
    if (error == ERROR_SUCCESS) session.durable_prefix = frontiers;
    return error;
}

std::string build_request(const Session& session, std::uint64_t lo, std::uint64_t hi,
                          bool ranged)
{
    std::string request;
    request += "GET " + session.url.target + " HTTP/1.1\r\n";
    request += "Host: " + session.url.authority() + "\r\n";
    request += "User-Agent: ZEYQEN/0.1.0\r\n";
    request += "Accept: */*\r\n";
    request += "Accept-Encoding: identity\r\n";
    request += "Connection: close\r\n";
    if (ranged) {
        request += "Range: bytes=" + std::to_string(lo) + "-";
        if (hi != 0) request += std::to_string(hi - 1);
        request += "\r\n";
    }
    request += "\r\n";
    return request;
}

struct Transport {
    network::SocketConnection socket;
    tls::TlsSession tls;
    bool secure = false;

    DWORD send(std::span<const std::byte> data)
    {
        if (!secure) return socket.send_all(data);
        const tls::TlsError error = tls.send_all(socket, data);
        if (error.ok()) return ERROR_SUCCESS;
        return error.code != ERROR_SUCCESS ? error.code : WSAECONNABORTED;
    }

    DWORD receive(std::span<std::byte> buffer, DWORD& received)
    {
        if (!secure) return socket.receive_some(buffer, received);
        std::size_t got = 0;
        const tls::TlsError error = tls.receive_some(socket, buffer, got);
        received = static_cast<DWORD>(got);
        if (error.ok()) return ERROR_SUCCESS;
        return error.code != ERROR_SUCCESS ? error.code : WSAECONNABORTED;
    }
};

DWORD open_transport(Session& session, zeyqen::platform::CompletionPort& port, Transport& out)
{
    DWORD error = out.socket.open(network::family(session.endpoint));
    if (error != ERROR_SUCCESS) return error;
    error = out.socket.connect(port, session.endpoint);
    if (error != ERROR_SUCCESS) return error;
    out.secure = session.url.secure();
    if (out.secure) {
        const tls::TlsError tls_error = out.tls.handshake(out.socket, session.url.host);
        if (!tls_error.ok()) return tls_error.code != ERROR_SUCCESS ? tls_error.code : WSAECONNABORTED;
    }
    return ERROR_SUCCESS;
}

void close_transport(Transport& transport)
{
    if (transport.secure) transport.tls.close(transport.socket);
    transport.socket.close();
}

bool transient(DWORD error)
{
    switch (error) {
    case WSAECONNRESET:
    case WSAECONNABORTED:
    case WSAETIMEDOUT:
    case ERROR_NETNAME_DELETED:
    case ERROR_SEM_TIMEOUT:
    case ERROR_OPERATION_ABORTED:
    case WSAENETRESET:
    case WSAEWOULDBLOCK:
        return true;
    default:
        return false;
    }
}

std::uint64_t now_ms()
{
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

void notify(Session& session, JobState state, std::string message)
{
    if (session.observer == nullptr || !*session.observer) return;
    JobStatus status;
    status.state = state;
    status.message = std::move(message);
    status.downloaded = session.progress.frontier_total.load();
    status.total = session.total_size;
    status.streams = 0;
    (*session.observer)(status);
}

} // namespace

const char* to_string(JobState state) noexcept
{
    switch (state) {
    case JobState::queued: return "queued";
    case JobState::probing: return "probing";
    case JobState::running: return "running";
    case JobState::paused: return "paused";
    case JobState::verifying: return "verifying";
    case JobState::placing: return "placing";
    case JobState::completed: return "completed";
    case JobState::failed: return "failed";
    case JobState::cancelled: return "cancelled";
    }
    return "unknown";
}

namespace {

std::wstring join_path(const std::wstring& directory, const std::wstring& name)
{
    if (directory.empty()) return name;
    std::wstring out = directory;
    if (out.back() != L'\\' && out.back() != L'/') out.push_back(L'\\');
    out += name;
    return out;
}

DWORD resolve_endpoint(const http::Url& url, network::Endpoint& endpoint)
{
    std::vector<network::Endpoint> endpoints;
    const DWORD dns = network::DnsResolver::resolve(url.host, std::to_string(url.port), endpoints);
    if (dns != 0) return dns;
    if (endpoints.empty()) return WSAHOST_NOT_FOUND;
    endpoint = endpoints.front();
    return ERROR_SUCCESS;
}

void initialize_progress(Session& session)
{
    session.progress.intervals.assign(session.plan.blocks.size(), IntervalSet{});
    session.progress.frontier.assign(session.plan.blocks.size(), 0);
    session.progress.block_starts.clear();
    session.progress.block_lengths.clear();
    for (const auto& block : session.plan.blocks) {
        session.progress.block_starts.push_back(block.lo);
        session.progress.block_lengths.push_back(block.hi - block.lo);
    }
    session.durable_prefix.assign(session.plan.blocks.size(), 0);
}

DWORD read_head(Transport& transport, http::HttpResponseParser& parser)
{
    std::byte buffer[16384];
    http::ParseState state = http::ParseState::need_more;
    while (state == http::ParseState::need_more) {
        DWORD received = 0;
        const DWORD error =
            transport.receive(std::span<std::byte>(buffer, sizeof(buffer)), received);
        if (error != ERROR_SUCCESS) return error;
        if (received == 0) return WSAECONNRESET;
        state = parser.feed(std::span<const std::byte>(buffer, received), false).state;
        if (state == http::ParseState::malformed) return ERROR_INVALID_DATA;
    }
    return ERROR_SUCCESS;
}

DWORD transfer_ranged_block(Session& session, std::uint32_t block_index)
{
    const auto& block = session.plan.blocks[block_index];
    auto port = zeyqen::platform::CompletionPort::create();
    if (!port) return ERROR_NOT_ENOUGH_MEMORY;

    Transport transport;
    DWORD error = open_transport(session, *port, transport);
    if (error != ERROR_SUCCESS) {
        close_transport(transport);
        return error;
    }

    const std::uint64_t cursor_start = block.lo + session.progress.frontier_of(block_index);
    if (cursor_start >= block.hi) {
        close_transport(transport);
        return ERROR_SUCCESS;
    }

    const std::string request = build_request(session, cursor_start, block.hi, true);
    error = transport.send(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(request.data()), request.size()));
    if (error != ERROR_SUCCESS) {
        close_transport(transport);
        return error;
    }

    http::HttpResponseParser parser;
    error = read_head(transport, parser);
    if (error != ERROR_SUCCESS) {
        close_transport(transport);
        return error;
    }
    if (parser.head().status != 206) {
        close_transport(transport);
        return ERROR_INVALID_DATA;
    }

    std::uint64_t cursor = cursor_start;
    const auto write_chunk = [&](std::span<const std::byte> data) -> DWORD {
        std::size_t offset = 0;
        while (offset < data.size()) {
            if (session.control->pause.load() || session.control->cancel.load() ||
                session.failed.load()) {
                return ERROR_REQUEST_ABORTED;
            }
            const std::size_t take = std::min<std::size_t>(data.size() - offset, kReadBuffer);
            const DWORD write_error =
                write_bytes(session, block_index, cursor, data.subspan(offset, take));
            if (write_error != ERROR_SUCCESS) return write_error;
            cursor += take;
            offset += take;
            session.limiter->consume(take);
            if (cursor >= block.hi) return ERROR_SUCCESS;
        }
        return ERROR_SUCCESS;
    };

    const auto remainder = parser.remainder();
    if (!remainder.empty()) {
        error = write_chunk(remainder);
        if (error != ERROR_SUCCESS) {
            close_transport(transport);
            return error;
        }
    }

    std::byte buffer[kReadBuffer];
    while (cursor < block.hi) {
        if (session.control->pause.load() || session.control->cancel.load() ||
            session.failed.load()) {
            close_transport(transport);
            return ERROR_REQUEST_ABORTED;
        }
        DWORD received = 0;
        error = transport.receive(std::span<std::byte>(buffer, sizeof(buffer)), received);
        if (error != ERROR_SUCCESS) {
            close_transport(transport);
            return error;
        }
        if (received == 0) break;
        error = write_chunk(std::span<const std::byte>(buffer, received));
        if (error != ERROR_SUCCESS) {
            close_transport(transport);
            return error;
        }
    }

    close_transport(transport);
    return cursor >= block.hi ? ERROR_SUCCESS : WSAECONNRESET;
}

DWORD transfer_sequential(Session& session)
{
    auto port = zeyqen::platform::CompletionPort::create();
    if (!port) return ERROR_NOT_ENOUGH_MEMORY;

    Transport transport;
    DWORD error = open_transport(session, *port, transport);
    if (error != ERROR_SUCCESS) {
        close_transport(transport);
        return error;
    }

    std::uint64_t cursor = session.progress.frontier_of(0);
    // Sequential mode never asks for a range: some servers answer ranged
    // requests with 403. On resume the already-held prefix is discarded.
    const std::string request = build_request(session, cursor, 0, false);
    error = transport.send(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(request.data()), request.size()));
    if (error != ERROR_SUCCESS) {
        close_transport(transport);
        return error;
    }

    http::HttpResponseParser parser;
    error = read_head(transport, parser);
    if (error != ERROR_SUCCESS) {
        close_transport(transport);
        return error;
    }
    if (parser.head().status != 200) {
        close_transport(transport);
        return ERROR_INVALID_DATA;
    }
    // The body always starts at byte 0; discard the already-held prefix.
    std::uint64_t skip = cursor;

    http::ChunkedDecoder decoder;
    const bool chunked = parser.body_plan().framing == http::BodyFraming::chunked;
    std::vector<std::byte> decoded(64 * 1024);

    const auto write_chunk = [&](std::span<const std::byte> data) -> DWORD {
        std::size_t offset = 0;
        if (skip > 0) {
            const std::size_t dropped = static_cast<std::size_t>(
                std::min<std::uint64_t>(skip, data.size()));
            skip -= dropped;
            offset += dropped;
        }
        while (offset < data.size()) {
            if (session.control->pause.load() || session.control->cancel.load() ||
                session.failed.load()) {
                return ERROR_REQUEST_ABORTED;
            }
            const std::size_t take = std::min<std::size_t>(data.size() - offset, kReadBuffer);
            const DWORD write_error = write_bytes(session, 0, cursor, data.subspan(offset, take));
            if (write_error != ERROR_SUCCESS) return write_error;
            cursor += take;
            offset += take;
            session.limiter->consume(take);
        }
        return ERROR_SUCCESS;
    };

    std::byte buffer[kReadBuffer];
    std::span<const std::byte> pending = parser.remainder();
    for (;;) {
        if (session.control->pause.load() || session.control->cancel.load() ||
            session.failed.load()) {
            close_transport(transport);
            return ERROR_REQUEST_ABORTED;
        }
        if (pending.empty()) {
            DWORD received = 0;
            error = transport.receive(std::span<std::byte>(buffer, sizeof(buffer)), received);
            if (error != ERROR_SUCCESS) {
                close_transport(transport);
                return error;
            }
            if (received == 0) break;
            pending = std::span<const std::byte>(buffer, received);
        }

        if (chunked) {
            const auto output = decoder.feed(pending, decoded, false);
            if (output.produced > 0) {
                error = write_chunk(std::span<const std::byte>(decoded.data(), output.produced));
                if (error != ERROR_SUCCESS) {
                    close_transport(transport);
                    return error;
                }
            }
            if (output.state == http::ChunkedDecoder::State::malformed) {
                close_transport(transport);
                return ERROR_INVALID_DATA;
            }
            pending = pending.subspan(output.consumed);
            if (output.state == http::ChunkedDecoder::State::complete) break;
        } else {
            error = write_chunk(pending);
            if (error != ERROR_SUCCESS) {
                close_transport(transport);
                return error;
            }
            pending = std::span<const std::byte>();
        }
    }

    close_transport(transport);
    return ERROR_SUCCESS;
}

void stream_main(Session& session, std::atomic<std::uint32_t>& next_block,
                 std::atomic<std::uint32_t>& active)
{
    for (;;) {
        if (session.control->pause.load() || session.control->cancel.load() ||
            session.failed.load()) {
            break;
        }
        const std::uint32_t index = next_block.fetch_add(1);
        if (index >= session.plan.blocks.size()) break;

        int attempts = 0;
        for (;;) {
            const DWORD error = session.ranged ? transfer_ranged_block(session, index)
                                               : transfer_sequential(session);
            if (error == ERROR_SUCCESS || error == ERROR_REQUEST_ABORTED) break;
            if (session.control->pause.load() || session.control->cancel.load() ||
                session.failed.load()) {
                break;
            }
            if (!transient(error) || ++attempts > kMaxRetries) {
                session.set_failure(error, "stream failed with error " + std::to_string(error));
                break;
            }
            Sleep(std::min<std::uint32_t>(5000u, 200u << attempts));
        }
        if (!session.ranged) break; // one sequential stream
    }
    active.fetch_sub(1);
}

DWORD verify_and_place(Session& session, std::wstring& final_path)
{
    session.writer.close();
    {
        std::lock_guard lock(session.journal_mutex);
        const DWORD error = session.journal.flush();
        if (error != ERROR_SUCCESS) return error;
    }

    notify(session, JobState::verifying, "verifying");
    Sha256Digest digest{};
    std::uint64_t hashed = 0;
    DWORD error = sha256_file(session.paths.staging, digest, hashed);
    if (error != ERROR_SUCCESS) return error;

    VerifiedPayload verified;
    verified.total_size = hashed;
    verified.sha256 = digest;
    verified.verify_flags = 0;
    error = append_and_flush(session, RecordKind::verified, 0, 0,
                             zeyqen::journal::encode_verified(verified));
    if (error != ERROR_SUCCESS) return error;

    notify(session, JobState::placing, "placing");
    const std::wstring preferred = zeyqen::platform::utf8_to_wide(session.preferred_name);
    for (unsigned attempt = 0; attempt < 1000; ++attempt) {
        const std::wstring candidate =
            attempt == 0 ? preferred : zeyqen::storage::numbered_basename(preferred, attempt);
        const std::wstring path = join_path(session.destination_directory, candidate);
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) continue;

        const std::string utf8 = zeyqen::platform::wide_to_utf8(candidate);
        error = append_and_flush(session, RecordKind::place_intent, 0, 0,
                                 zeyqen::journal::encode_basename(BasenamePayload{utf8}));
        if (error != ERROR_SUCCESS) return error;

        error = zeyqen::storage::place_exact(session.paths.staging, path);
        if (error == ERROR_SUCCESS) {
            final_path = path;
            return append_and_flush(session, RecordKind::placed, 0, 0,
                                    zeyqen::journal::encode_basename(BasenamePayload{utf8}));
        }
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) return error;
    }
    return ERROR_ALREADY_EXISTS;
}

DWORD run_session(Session& session, const DownloadId& id, bool resume)
{
    (void)id;
    auto writer_port = zeyqen::platform::CompletionPort::create();
    if (!writer_port) return ERROR_NOT_ENOUGH_MEMORY;
    session.writer_port = &*writer_port;

    zeyqen::storage::VolumeInfo volume;
    const bool sparse = zeyqen::storage::probe_volume(session.destination_directory, volume) ==
                            ERROR_SUCCESS &&
                        volume.sparse_supported;

    DWORD error = session.writer.open(session.paths.staging, *writer_port, sparse,
                                     session.total_known ? session.total_size : 0, !resume);
    if (error != ERROR_SUCCESS) return error;

    zeyqen::writer::DurabilityExecutor durability(8, 2);
    std::atomic<bool> checkpoint_running{false};
    const auto request_checkpoint = [&]() -> DWORD {
        if (checkpoint_running.exchange(true)) return ERROR_SUCCESS;
        auto promise = std::make_shared<std::promise<DWORD>>();
        std::future<DWORD> future = promise->get_future();
        if (!durability.submit([&session, promise, &checkpoint_running] {
                promise->set_value(checkpoint(session));
                checkpoint_running.store(false);
            })) {
            checkpoint_running.store(false);
            return ERROR_SUCCESS;
        }
        return future.get();
    };

    notify(session, JobState::running, "downloading");

    std::atomic<std::uint32_t> next_block{0};
    const std::uint32_t stream_count =
        session.ranged
            ? std::min<std::uint32_t>(session.options.connections == 0
                                         ? std::min<std::uint32_t>(kDefaultConnections,
                                                                  static_cast<std::uint32_t>(
                                                                      session.plan.blocks.size()))
                                         : session.options.connections,
                                     static_cast<std::uint32_t>(session.plan.blocks.size()))
            : 1;
    std::atomic<std::uint32_t> active{stream_count};
    std::vector<std::thread> threads;
    threads.reserve(stream_count);
    for (std::uint32_t i = 0; i < stream_count; ++i) {
        threads.emplace_back([&session, &next_block, &active] {
            stream_main(session, next_block, active);
        });
    }

    std::uint64_t last_checkpoint = now_ms();
    std::uint64_t last_sample = now_ms();
    std::uint64_t last_bytes = 0;
    while (active.load() > 0) {
        Sleep(200);
        const std::uint64_t bytes = session.progress.received.load();
        const std::uint64_t now = now_ms();
        const std::uint64_t speed =
            now > last_sample ? (bytes - last_bytes) * 1000 / (now - last_sample) : 0;
        last_sample = now;
        last_bytes = bytes;

        if (session.observer != nullptr && *session.observer) {
            JobStatus status;
            status.state = JobState::running;
            status.downloaded = session.progress.frontier_total.load();
            status.total = session.total_size;
            status.streams = stream_count;
            status.bytes_per_second = speed;
            (*session.observer)(status);
        }

        if (now - last_checkpoint >= kCheckpointIntervalMs) {
            last_checkpoint = now;
            const DWORD checkpoint_error = request_checkpoint();
            if (checkpoint_error != ERROR_SUCCESS) {
                session.set_failure(checkpoint_error, "checkpoint failed");
            }
        }
    }
    for (std::thread& thread : threads) thread.join();

    error = request_checkpoint();
    durability.drain();
    if (error != ERROR_SUCCESS) return error;

    if (session.failed.load()) return session.failure.load();

    if (session.control->cancel.load()) {
        append_and_flush(session, RecordKind::state, 0, 0,
                         zeyqen::journal::encode_state({static_cast<std::uint32_t>(
                             DurableState::cancelled)}));
        session.writer.close();
        DeleteFileW(session.paths.staging.c_str());
        notify(session, JobState::cancelled, "cancelled");
        return ERROR_CANCELLED;
    }
    if (session.control->pause.load()) {
        append_and_flush(session, RecordKind::state, 0, 0,
                         zeyqen::journal::encode_state(
                             {static_cast<std::uint32_t>(DurableState::paused)}));
        session.writer.close();
        notify(session, JobState::paused, "paused");
        return ERROR_REQUEST_ABORTED;
    }

    // Completion: every block must be fully covered when the size is known.
    // An unknown-size sequential transfer is complete once the peer closed
    // cleanly (any short transfer returned an error earlier).
    if (session.total_known) {
        std::lock_guard lock(session.progress.mutex);
        for (std::uint32_t block = 0; block < session.progress.frontier.size(); ++block) {
            if (session.progress.frontier[block] != session.progress.block_lengths[block]) {
                return ERROR_HANDLE_EOF;
            }
        }
    }

    std::wstring final_path;
    error = verify_and_place(session, final_path);
    if (error != ERROR_SUCCESS) return error;

    JobStatus status;
    status.state = JobState::completed;
    status.downloaded = session.total_known ? session.total_size
                                          : session.progress.frontier_total.load();
    status.total = status.downloaded;
    status.final_path = zeyqen::platform::wide_to_utf8(final_path);
    if (session.observer != nullptr && *session.observer) (*session.observer)(status);
    return ERROR_SUCCESS;
}

DWORD initialize_session(Session& session, const DownloadId& id, const JobOptions& options,
                         const http::Url& url, const ProbeResult& probe_result)
{
    session.url = url;
    session.options = options;
    session.paths = download_paths(id);
    session.paths.staging = staging_path(options.destination_directory, id);
    session.destination_directory = options.destination_directory;
    session.total_known = probe_result.total_size_known && probe_result.total_size > 0;
    session.total_size = probe_result.total_size;
    session.ranged = probe_result.range_supported && session.total_known;
    session.etag = probe_result.etag;
    session.last_modified = probe_result.last_modified;
    session.content_type = probe_result.content_type;
    session.preferred_name = sanitize_filename(
        options.preferred_name.empty() ? basename_from_target(url.target) : options.preferred_name);
    session.limiter = std::make_unique<SpeedLimiter>(options.speed_limit);

    DWORD error = resolve_endpoint(url, session.endpoint);
    if (error != ERROR_SUCCESS) return error;

    if (session.ranged) {
        planner::PlanError plan_error = planner::PlanError::none;
        session.plan = planner::make_plan({session.total_size, true}, {}, plan_error);
        if (plan_error != planner::PlanError::none) return ERROR_INVALID_PARAMETER;
    } else {
        session.plan.sequential = true;
        planner::Block block;
        block.index = 0;
        block.lo = 0;
        block.hi = session.total_known ? session.total_size : UINT64_MAX;
        session.plan.blocks.push_back(block);
        session.plan.total_size = session.total_known ? session.total_size : 0;
    }
    initialize_progress(session);
    return ERROR_SUCCESS;
}

DWORD create_journal(Session& session, const DownloadId& id)
{
    JournalHeader header;
    header.download_id = id;
    header.total_size = session.total_known ? session.total_size : 0;
    header.block_size = session.ranged ? 1024 * 1024 : 0;
    header.block_count =
        session.ranged ? static_cast<std::uint32_t>(session.plan.blocks.size()) : 0;

    DWORD error = zeyqen::journal::JournalFile::create(session.paths.journal, header);
    if (error != ERROR_SUCCESS) return error;

    error = session.journal.open(session.paths.journal, zeyqen::journal::kHeaderLength, 1);
    if (error != ERROR_SUCCESS) return error;
    session.next_sequence = 1;

    IdentityPayload identity;
    identity.total_size = header.total_size;
    identity.flags = (session.etag.empty() ? 0u : 1u) | (session.last_modified.empty() ? 0u : 2u);
    Sha256 hasher;
    const std::string text = session.url.origin() + session.url.target;
    hasher.update(std::span<const std::byte>(reinterpret_cast<const std::byte*>(text.data()),
                                            text.size()));
    identity.url_sha256 = hasher.finish();
    identity.etag = session.etag;
    identity.last_modified = session.last_modified;
    return append_and_flush(session, RecordKind::identity, 0, 0,
                            zeyqen::journal::encode_identity(identity));
}

QueueMetadata queue_from(const DownloadId& id, const Session& session)
{
    QueueMetadata queue;
    queue.download_id = id;
    queue.url = session.url.origin() + session.url.target;
    queue.destination_directory = zeyqen::platform::wide_to_utf8(session.destination_directory);
    queue.basename = session.preferred_name;
    return queue;
}

DWORD prepare_remote(const std::string& url_text, http::Url& url, ProbeResult& result)
{
    const auto parsed = http::parse_url(url_text);
    if (!parsed) return ERROR_INVALID_PARAMETER;
    url = *parsed;
    result = probe(url);
    if (result.ok()) return ERROR_SUCCESS;
    if (result.classification == ProbeClassification::range_forbidden) {
        // A ranged probe was refused; whole-file mode is still possible if a
        // normal GET works, which the sequential stream will find out.
        result.classification = ProbeClassification::whole_file;
        result.range_supported = false;
        result.error.clear();
        return ERROR_SUCCESS;
    }
    return result.status != 0 ? ERROR_INVALID_DATA : ERROR_CONNECTION_REFUSED;
}

} // namespace

DWORD add_download(const JobOptions& options, JobControl& control,
                   const StatusObserver& observer, DownloadId& id)
{
    const network::WinsockRuntime winsock;
    if (!winsock.ok()) return static_cast<DWORD>(winsock.error());

    http::Url url;
    ProbeResult probe_result;
    DWORD error = prepare_remote(options.url, url, probe_result);
    if (error != ERROR_SUCCESS) return error;

    id = generate_download_id();
    error = ensure_download_directory(id);
    if (error != ERROR_SUCCESS) return error;
    error = ensure_directory(options.destination_directory);
    if (error != ERROR_SUCCESS) return error;

    Session session;
    session.control = &control;
    session.observer = &observer;
    error = initialize_session(session, id, options, url, probe_result);
    if (error != ERROR_SUCCESS) return error;

    error = zeyqen::journal::write_queue_metadata(session.paths.queue_metadata,
                                                 queue_from(id, session));
    if (error != ERROR_SUCCESS) return error;

    error = create_journal(session, id);
    if (error != ERROR_SUCCESS) return error;

    return run_session(session, id, false);
}

DWORD resume_download(const DownloadId& id, JobControl& control, const StatusObserver& observer)
{
    const network::WinsockRuntime winsock;
    if (!winsock.ok()) return static_cast<DWORD>(winsock.error());

    DownloadPaths paths = download_paths(id);
    QueueMetadata queue;
    DWORD error = zeyqen::journal::read_queue_metadata(paths.queue_metadata, queue);
    if (error != ERROR_SUCCESS) return error;
    paths.staging = staging_path(zeyqen::platform::utf8_to_wide(queue.destination_directory), id);

    JournalScan scan;
    error = zeyqen::journal::JournalFile::scan(paths.journal, scan);
    if (error != ERROR_SUCCESS) return error;
    const zeyqen::journal::RecoveredState recovered = zeyqen::journal::apply_records(scan.records);

    http::Url url;
    ProbeResult probe_result;
    error = prepare_remote(queue.url, url, probe_result);
    if (error != ERROR_SUCCESS) return error;

    JobOptions options;
    options.url = queue.url;
    options.destination_directory = zeyqen::platform::utf8_to_wide(queue.destination_directory);
    options.preferred_name = queue.basename;

    if (recovered.has_identity && probe_result.ok()) {
        const bool changed =
            recovered.identity.etag != probe_result.etag ||
            recovered.identity.last_modified != probe_result.last_modified ||
            (recovered.identity.total_size != 0 &&
             recovered.identity.total_size != probe_result.total_size);
        if (changed) {
            DeleteFileW(paths.staging.c_str());
            DeleteFileW(paths.journal.c_str());
            DownloadId fresh{};
            return add_download(options, control, observer, fresh);
        }
    }

    if (recovered.has_verified) {
        // Placement recovery: staging may or may not still exist.
        const std::string name =
            recovered.has_place_intent ? recovered.place_intent_name : queue.basename;
        const std::wstring final_path =
            join_path(options.destination_directory, zeyqen::platform::utf8_to_wide(name));
        if (GetFileAttributesW(paths.staging.c_str()) != INVALID_FILE_ATTRIBUTES) {
            Session session;
            session.control = &control;
            session.observer = &observer;
            error = initialize_session(session, id, options, url, probe_result);
            if (error != ERROR_SUCCESS) return error;
            session.paths = paths;
            error = session.journal.open(paths.journal, scan.valid_length,
                                         scan.last_sequence + 1);
            if (error != ERROR_SUCCESS) return error;
            session.next_sequence = scan.last_sequence + 1;
            std::wstring placed;
            error = verify_and_place(session, placed);
            return error;
        }
        if (GetFileAttributesW(final_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            Sha256Digest digest{};
            std::uint64_t hashed = 0;
            error = sha256_file(final_path, digest, hashed);
            if (error != ERROR_SUCCESS) return error;
            if (hashed == recovered.verified.total_size && digest == recovered.verified.sha256) {
                return ERROR_SUCCESS;
            }
            return ERROR_FILE_CORRUPT;
        }
        return ERROR_FILE_NOT_FOUND;
    }

    Session session;
    session.control = &control;
    session.observer = &observer;
    error = initialize_session(session, id, options, url, probe_result);
    if (error != ERROR_SUCCESS) return error;

    if (scan.torn_tail) {
        error = zeyqen::journal::JournalFile::truncate(paths.journal, scan.valid_length);
        if (error != ERROR_SUCCESS) return error;
    }
    error = session.journal.open(paths.journal, scan.valid_length, scan.last_sequence + 1);
    if (error != ERROR_SUCCESS) return error;
    session.next_sequence = scan.last_sequence + 1;

    // Recovered frontiers, clamped cumulatively to the staging file size.
    LARGE_INTEGER staging_size{};
    HANDLE staging = CreateFileW(paths.staging.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (staging != INVALID_HANDLE_VALUE) {
        GetFileSizeEx(staging, &staging_size);
        CloseHandle(staging);
    }
    std::uint64_t allowed = static_cast<std::uint64_t>(staging_size.QuadPart);
    {
        std::lock_guard lock(session.progress.mutex);
        for (std::uint32_t block = 0; block < session.progress.frontier.size(); ++block) {
            const auto found = recovered.block_prefixes.find(block);
            const std::uint64_t claimed = found == recovered.block_prefixes.end() ? 0 : found->second;
            const std::uint64_t take = std::min({claimed, session.progress.block_lengths[block], allowed});
            session.progress.frontier[block] = take;
            session.progress.intervals[block].add(0, take);
            session.durable_prefix[block] = take;
            allowed -= take;
        }
        std::uint64_t total = 0;
        for (const std::uint64_t value : session.progress.frontier) total += value;
        session.progress.frontier_total.store(total);
    }

    return run_session(session, id, true);
}

DWORD cancel_download(const DownloadId& id)
{
    DownloadPaths paths = download_paths(id);
    QueueMetadata queue;
    if (zeyqen::journal::read_queue_metadata(paths.queue_metadata, queue) == ERROR_SUCCESS) {
        paths.staging = staging_path(zeyqen::platform::utf8_to_wide(queue.destination_directory), id);
    }
    JournalScan scan;
    const DWORD error = zeyqen::journal::JournalFile::scan(paths.journal, scan);
    if (error != ERROR_SUCCESS) return error;
    if (scan.valid_length < zeyqen::journal::kHeaderLength) return ERROR_FILE_INVALID;

    JournalWriter writer;
    DWORD append_error = writer.open(paths.journal, scan.valid_length, scan.last_sequence + 1);
    if (append_error == ERROR_SUCCESS) {
        JournalRecord record;
        record.sequence = scan.last_sequence + 1;
        record.kind = RecordKind::state;
        record.payload = zeyqen::journal::encode_state(
            {static_cast<std::uint32_t>(DurableState::cancelled)});
        append_error = writer.append(record);
        if (append_error == ERROR_SUCCESS) append_error = writer.flush();
        writer.close();
    }
    if (append_error != ERROR_SUCCESS) return append_error;
    DeleteFileW(paths.staging.c_str());
    return ERROR_SUCCESS;
}

namespace {

DWORD summarize(const DownloadId& id, DownloadSummary& out)
{
    out = {};
    out.id = id;
    const DownloadPaths paths = download_paths(id);
    QueueMetadata queue;
    const DWORD queue_error = zeyqen::journal::read_queue_metadata(paths.queue_metadata, queue);
    if (queue_error == ERROR_SUCCESS) {
        out.url = queue.url;
        out.basename = queue.basename;
        out.destination = zeyqen::platform::utf8_to_wide(queue.destination_directory);
    }
    JournalScan scan;
    const DWORD scan_error = zeyqen::journal::JournalFile::scan(paths.journal, scan);
    if (scan_error != ERROR_SUCCESS) return queue_error == ERROR_SUCCESS ? scan_error : queue_error;
    const zeyqen::journal::RecoveredState state = zeyqen::journal::apply_records(scan.records);
    out.downloaded = state.durable_frontier;
    out.total = scan.header.total_size;
    out.state = JobState::running;
    if (state.has_placed) {
        out.state = JobState::completed;
        out.final_path = zeyqen::platform::wide_to_utf8(
            join_path(out.destination, zeyqen::platform::utf8_to_wide(state.placed_name)));
    } else if (state.has_state) {
        switch (static_cast<DurableState>(state.state.state)) {
        case DurableState::paused: out.state = JobState::paused; break;
        case DurableState::cancelled: out.state = JobState::cancelled; break;
        case DurableState::running: out.state = JobState::running; break;
        }
    } else if (state.has_verified) {
        out.state = JobState::placing;
    }
    return ERROR_SUCCESS;
}

} // namespace

DWORD list_downloads(std::vector<DownloadSummary>& out)
{
    out.clear();
    for (const DownloadId& id : list_download_ids()) {
        DownloadSummary summary;
        if (summarize(id, summary) == ERROR_SUCCESS) out.push_back(summary);
    }
    return ERROR_SUCCESS;
}

DWORD download_status(const DownloadId& id, DownloadSummary& out)
{
    return summarize(id, out);
}

} // namespace zeyqen::download
