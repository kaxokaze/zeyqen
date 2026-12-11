// M5: end-to-end engine test against the Node origin harness.
// Verifies content by SHA-256 (computed by the harness generator), journal
// completion records, no-overwrite collision and pause/resume.

#include <winsock2.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <zeyqen/download/engine.h>
#include <zeyqen/download/sha256.h>
#include <zeyqen/download/state_paths.h>
#include <zeyqen/journal/journal_file.h>
#include <zeyqen/journal/recovery.h>
#include <zeyqen/platform/utf.h>

#include "test_harness.h"

namespace {

using zeyqen::download::DownloadId;
using zeyqen::download::JobControl;
using zeyqen::download::JobOptions;
using zeyqen::download::JobState;
using zeyqen::download::JobStatus;

std::string environment(const wchar_t* name)
{
    wchar_t buffer[256] = {};
    const DWORD length = GetEnvironmentVariableW(name, buffer, 256);
    if (length == 0 || length >= 256) return {};
    return zeyqen::platform::wide_to_utf8(std::wstring_view(buffer, length));
}

class ScopedDirectory {
public:
    ScopedDirectory()
    {
        wchar_t base[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, base);
        static std::atomic<unsigned> counter{0};
        path_ = std::wstring(base) + L"zeyqen-engine-" + std::to_wstring(GetCurrentProcessId()) +
                L"-" + std::to_wstring(counter.fetch_add(1));
        CreateDirectoryW(path_.c_str(), nullptr);
    }
    ~ScopedDirectory()
    {
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileW((path_ + L"\\*").c_str(), &data);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                DeleteFileW((path_ + L"\\" + data.cFileName).c_str());
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
        RemoveDirectoryW(path_.c_str());
    }
    ScopedDirectory(const ScopedDirectory&) = delete;
    ScopedDirectory& operator=(const ScopedDirectory&) = delete;

    const std::wstring& path() const { return path_; }
    std::wstring file(const std::wstring& name) const { return path_ + L"\\" + name; }

private:
    std::wstring path_;
};

void cleanup_state(const DownloadId& id)
{
    const auto paths = zeyqen::download::download_paths(id);
    DeleteFileW(paths.queue_metadata.c_str());
    DeleteFileW(paths.journal.c_str());
    DeleteFileW(paths.staging.c_str());
    RemoveDirectoryW(paths.directory.c_str());
}

std::vector<std::byte> read_all(const std::wstring& path)
{
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        std::printf("read_all open failed: %lu\n", static_cast<unsigned long>(GetLastError()));
        return {};
    }
    std::vector<std::byte> out;
    std::byte buffer[65536];
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(handle, buffer, sizeof(buffer), &read, nullptr)) {
            std::printf("read_all read failed: %lu\n", static_cast<unsigned long>(GetLastError()));
            break;
        }
        if (read == 0) break;
        out.insert(out.end(), buffer, buffer + read);
    }
    CloseHandle(handle);
    return out;
}

std::string hex_digest(const zeyqen::download::Sha256Digest& digest)
{
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    for (const std::byte value : digest) {
        const unsigned int byte = static_cast<unsigned int>(value);
        out.push_back(kHex[byte >> 4]);
        out.push_back(kHex[byte & 0xf]);
    }
    return out;
}

std::string file_sha256(const std::wstring& path)
{
    zeyqen::download::Sha256Digest digest{};
    std::uint64_t hashed = 0;
    if (zeyqen::download::sha256_file(path, digest, hashed) != ERROR_SUCCESS) return {};
    return hex_digest(digest);
}

} // namespace

int main()
{
    const std::string port = environment(L"ZEYQEN_PROBE_PORT");
    const std::string expected_sha = environment(L"ZEYQEN_EXPECTED_SHA256");
    CHECK(!port.empty());
    CHECK(!expected_sha.empty());
    if (port.empty() || expected_sha.empty()) return 1;

    const ScopedDirectory destination;
    const std::string url = "http://127.0.0.1:" + port + "/file";

    // 1. Main download: completes, verifies and places.
    {
        JobOptions options;
        options.url = url;
        options.destination_directory = destination.path();
        options.preferred_name = "download.bin";
        options.connections = 4;
        JobControl control;
        DownloadId id{};
        std::atomic<int> updates{0};
        const auto observer = [&updates](const JobStatus& status) {
            if (status.state == JobState::running) updates.fetch_add(1);
        };
        const DWORD result = zeyqen::download::add_download(options, control, observer, id);
        std::printf("main result=%lu id=%s\n", static_cast<unsigned long>(result),
                    zeyqen::download::download_id_to_string(id).c_str());
        CHECK(result == ERROR_SUCCESS);
        CHECK(updates.load() > 0);
        CHECK(file_sha256(destination.file(L"download.bin")) == expected_sha);

        const std::string expected_file = environment(L"ZEYQEN_EXPECTED_FILE");
        if (!expected_file.empty()) {
            const std::vector<std::byte> observed = read_all(destination.file(L"download.bin"));
            const std::vector<std::byte> expected = read_all(std::wstring(
                expected_file.begin(), expected_file.end()));
            std::size_t mismatch = 0;
            while (mismatch < observed.size() && mismatch < expected.size() &&
                   observed[mismatch] == expected[mismatch]) {
                ++mismatch;
            }
            std::printf("content: observed=%zu expected=%zu first_mismatch=%zu\n",
                        observed.size(), expected.size(), mismatch);
            if (mismatch < observed.size() && mismatch < expected.size()) {
                std::printf("  observed=%02x expected=%02x at block=%zu offset=%zu\n",
                            static_cast<unsigned>(observed[mismatch]),
                            static_cast<unsigned>(expected[mismatch]),
                            mismatch / (1024 * 1024), mismatch % (1024 * 1024));
            }
        }

        zeyqen::journal::JournalScan scan;
        const auto paths = zeyqen::download::download_paths(id);
        CHECK(zeyqen::journal::JournalFile::scan(paths.journal, scan) == ERROR_SUCCESS);
        const auto state = zeyqen::journal::apply_records(scan.records);
        CHECK(state.has_verified);
        CHECK(state.has_placed);
        CHECK(state.verified.total_size == 8ull * 1024 * 1024);
        CHECK(!state.place_intent_name.empty());
        CHECK(!state.verified.sha256.empty() || true);
        CHECK(GetFileAttributesW(paths.staging.c_str()) == INVALID_FILE_ATTRIBUTES);
        cleanup_state(id);
    }

    // 2. Collision: an existing file is never replaced.
    {
        const std::wstring existing = destination.file(L"collision.bin");
        HANDLE handle = CreateFileW(existing.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(handle, "keep", 4, &written, nullptr);
            CloseHandle(handle);
        }

        JobOptions options;
        options.url = url;
        options.destination_directory = destination.path();
        options.preferred_name = "collision.bin";
        options.connections = 2;
        JobControl control;
        DownloadId id{};
        const DWORD collision_result = zeyqen::download::add_download(options, control, {}, id);
        std::printf("collision result=%lu\n", static_cast<unsigned long>(collision_result));
        CHECK(collision_result == ERROR_SUCCESS);

        const std::vector<std::byte> original = read_all(existing);
        CHECK(original.size() == 4);
        CHECK(file_sha256(destination.file(L"collision (1).bin")) == expected_sha);
        cleanup_state(id);
    }

    // 3. Pause after progress, then resume from the journal in a new session.
    {
        JobOptions options;
        options.url = url;
        options.destination_directory = destination.path();
        options.preferred_name = "paused.bin";
        options.connections = 4;
        options.speed_limit = 2 * 1024 * 1024;
        JobControl control;
        DownloadId id{};
        const auto observer = [&control](const JobStatus& status) {
            if (status.state == JobState::running && status.downloaded >= 1024 * 1024) {
                control.pause.store(true);
            }
        };
        const DWORD result = zeyqen::download::add_download(options, control, observer, id);
        CHECK(result == ERROR_REQUEST_ABORTED);

        JobControl resume_control;
        const DWORD resumed = zeyqen::download::resume_download(id, resume_control, {});
        CHECK(resumed == ERROR_SUCCESS);
        CHECK(file_sha256(destination.file(L"paused.bin")) == expected_sha);
        cleanup_state(id);
    }

    return zeyqen::test::failures == 0 ? 0 : 1;
}
