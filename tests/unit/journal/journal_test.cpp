// M3: journal codec, every-byte truncation and corruption sweeps, queue
// metadata, recovery matrix and compaction.

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <zeyqen/journal/crc32c.h>
#include <zeyqen/journal/journal_codec.h>
#include <zeyqen/journal/journal_file.h>
#include <zeyqen/journal/queue_metadata.h>
#include <zeyqen/journal/recovery.h>

#include "test_harness.h"

namespace {

using namespace zeyqen::journal;

class TempDirectory {
public:
    TempDirectory()
    {
        wchar_t base[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, base);
        static unsigned counter = 0;
        path_ = std::wstring(base) + L"zeyqen-journal-test-" +
                std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(counter++);
        CreateDirectoryW(path_.c_str(), nullptr);
    }
    ~TempDirectory()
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
    [[nodiscard]] std::wstring file(const std::wstring& name) const { return path_ + L"\\" + name; }

private:
    std::wstring path_;
};

std::vector<std::byte> text(std::string_view value)
{
    std::vector<std::byte> out(value.size());
    std::memcpy(out.data(), value.data(), value.size());
    return out;
}

JournalHeader test_header()
{
    JournalHeader header;
    for (std::size_t i = 0; i < header.download_id.size(); ++i) {
        header.download_id[i] = static_cast<std::byte>(i + 1);
    }
    header.total_size = 4096;
    header.block_size = 1024;
    header.block_count = 4;
    return header;
}

JournalRecord make_record(std::uint64_t sequence, RecordKind kind, std::vector<std::byte> payload,
                          std::uint32_t block = 0, std::uint64_t prefix = 0)
{
    JournalRecord record;
    record.sequence = sequence;
    record.block_index = block;
    record.durable_prefix = prefix;
    record.kind = kind;
    record.payload = std::move(payload);
    return record;
}

std::vector<JournalRecord> representative_records()
{
    IdentityPayload identity;
    identity.total_size = 4096;
    identity.flags = 3;
    identity.url_sha256[0] = std::byte{7};
    identity.etag = "\"abc\"";
    identity.last_modified = "Mon, 01 Jan 2026 00:00:00 GMT";

    VerifiedPayload verified;
    verified.total_size = 4096;
    verified.sha256[0] = std::byte{9};
    verified.verify_flags = 1;

    SummaryPayload summary;
    summary.block_index = 1;
    summary.durable_prefix = 1024;

    return {
        make_record(1, RecordKind::identity, encode_identity(identity)),
        make_record(2, RecordKind::progress, {}, 0, 512),
        make_record(3, RecordKind::summary, encode_summary(summary), 1, 1024),
        make_record(4, RecordKind::state, encode_state(StatePayload{1})),
        make_record(5, RecordKind::fill_frontier, encode_fill_frontier(FillFrontierPayload{2048})),
        make_record(6, RecordKind::verified, encode_verified(verified)),
        make_record(7, RecordKind::place_intent, encode_basename(BasenamePayload{"file.bin"})),
        make_record(8, RecordKind::placed, encode_basename(BasenamePayload{"file.bin"})),
    };
}

std::vector<std::byte> build_journal()
{
    const auto header = encode_header(test_header());
    std::vector<std::byte> out(header.begin(), header.end());
    for (const JournalRecord& record : representative_records()) {
        const auto encoded = encode_record(record);
        out.insert(out.end(), encoded.begin(), encoded.end());
    }
    return out;
}

void write_file(const std::wstring& path, std::span<const std::byte> data)
{
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(handle, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(handle);
}

void test_crc()
{
    CHECK(crc32c(text("123456789")) == 0xE3069283u);
    CHECK(crc32c(std::span<const std::byte>()) == 0u);
}

void test_header_codec()
{
    const JournalHeader header = test_header();
    const auto encoded = encode_header(header);
    const auto decoded = decode_header(encoded);
    CHECK(decoded.error == CodecError::none);
    CHECK(decoded.header.total_size == 4096);
    CHECK(decoded.header.block_count == 4);
    CHECK(decoded.header.download_id == header.download_id);

    auto corrupt = encoded;
    corrupt[0] = std::byte{'X'};
    CHECK(decode_header(corrupt).error == CodecError::bad_magic);

    corrupt = encoded;
    corrupt[4] = std::byte{4};
    CHECK(decode_header(corrupt).error == CodecError::bad_version);

    corrupt = encoded;
    corrupt[12] = std::byte{1};
    CHECK(decode_header(corrupt).error == CodecError::bad_reserved);

    corrupt = encoded;
    corrupt[20] ^= std::byte{0x01};
    CHECK(decode_header(corrupt).error == CodecError::bad_crc);

    CHECK(decode_header(std::span<const std::byte>(encoded.data(), 10)).error ==
          CodecError::truncated);
}

void test_record_codec()
{
    for (const JournalRecord& record : representative_records()) {
        const auto encoded = encode_record(record);
        CHECK(!encoded.empty());
        const auto decoded = decode_record(encoded);
        CHECK(decoded.error == CodecError::none);
        CHECK(decoded.length == encoded.size());
        CHECK(decoded.record.sequence == record.sequence);
        CHECK(decoded.record.kind == record.kind);
        CHECK(decoded.record.payload == record.payload);

        auto corrupt = encoded;
        corrupt[21] = std::byte{1};
        CHECK(decode_record(corrupt).error == CodecError::bad_reserved);

        corrupt = encoded;
        corrupt[20] = std::byte{9};
        CHECK(decode_record(corrupt).error == CodecError::bad_kind);

        if (encoded.size() > kRecordPrefixLength) {
            corrupt = encoded;
            corrupt[kRecordPrefixLength] ^= std::byte{0x01};
            CHECK(decode_record(corrupt).error == CodecError::bad_crc);
        }

        corrupt = encoded;
        corrupt[22] = std::byte{0};
        corrupt[23] = std::byte{0};
        CHECK(decode_record(corrupt).error == CodecError::bad_length);

        CHECK(decode_record(std::span<const std::byte>(encoded.data(), encoded.size() - 1)).error ==
              CodecError::truncated);
    }

    // Payload schema validation.
    const auto bad_state = encode_record(make_record(1, RecordKind::state, {}));
    CHECK(decode_record(bad_state).error == CodecError::bad_payload);
}

void test_truncation_sweep(const TempDirectory& temp)
{
    const std::vector<std::byte> journal = build_journal();

    // Expected valid prefix per length, computed from the pristine records.
    std::vector<std::uint64_t> record_ends;
    {
        std::size_t offset = kHeaderLength;
        while (offset < journal.size()) {
            const auto decoded = decode_record(std::span<const std::byte>(journal.data() + offset,
                                                                          journal.size() - offset));
            if (decoded.error != CodecError::none) break;
            offset += decoded.length;
            record_ends.push_back(offset);
        }
    }

    const std::wstring path = temp.file(L"truncate.jnl");
    int checked = 0;
    for (std::size_t length = 0; length <= journal.size(); ++length) {
        write_file(path, std::span<const std::byte>(journal.data(), length));
        JournalScan scan;
        const DWORD error = JournalFile::scan(path, scan);
        CHECK(error == ERROR_SUCCESS);
        CHECK(scan.valid_length <= length);

        std::uint64_t expected_valid = 0;
        if (length >= kHeaderLength) {
            expected_valid = kHeaderLength;
            for (const std::uint64_t end : record_ends) {
                if (end <= length) expected_valid = end;
            }
        }
        CHECK(scan.valid_length == expected_valid);
        CHECK(scan.torn_tail == (expected_valid != length));
        ++checked;
    }
    CHECK(checked == static_cast<int>(journal.size()) + 1);
}

void test_corruption_sweep(const TempDirectory& temp)
{
    const std::vector<std::byte> journal = build_journal();
    const std::wstring path = temp.file(L"corrupt.jnl");

    // Record boundaries in the pristine journal.
    std::vector<std::size_t> record_starts;
    {
        std::size_t offset = kHeaderLength;
        while (offset < journal.size()) {
            record_starts.push_back(offset);
            const auto decoded = decode_record(std::span<const std::byte>(journal.data() + offset,
                                                                          journal.size() - offset));
            if (decoded.error != CodecError::none) break;
            offset += decoded.length;
        }
    }

    int checks = 0;
    for (std::size_t position = 0; position < journal.size(); ++position) {
        for (int bit = 0; bit < 8; ++bit) {
            std::vector<std::byte> corrupted = journal;
            corrupted[position] ^= static_cast<std::byte>(1u << bit);
            write_file(path, corrupted);

            JournalScan scan;
            CHECK(JournalFile::scan(path, scan) == ERROR_SUCCESS);

            if (position < kHeaderLength) {
                CHECK(scan.records.empty());
                CHECK(scan.stop_reason != CodecError::none);
                continue;
            }

            // Records entirely before the corrupted record must be accepted;
            // nothing that spans the corruption may be.
            std::size_t corrupted_record = 0;
            for (std::size_t index = 0; index < record_starts.size(); ++index) {
                if (position >= record_starts[index]) corrupted_record = index;
            }
            CHECK(scan.records.size() == corrupted_record);
            CHECK(scan.stop_reason != CodecError::none);
            ++checks;
        }
    }
    CHECK(checks > 0);
}

void test_sequence_validation(const TempDirectory& temp)
{
    const std::wstring path = temp.file(L"sequence.jnl");
    CHECK(JournalFile::create(path, test_header()) == ERROR_SUCCESS);
    JournalScan scan;
    CHECK(JournalFile::scan(path, scan) == ERROR_SUCCESS);
    const std::uint64_t offset = scan.valid_length;

    JournalWriter writer;
    CHECK(writer.open(path, offset, 1) == ERROR_SUCCESS);
    CHECK(writer.append(make_record(1, RecordKind::progress, {}, 0, 100)) == ERROR_SUCCESS);
    // Out-of-contract sequence is rejected by the writer.
    CHECK(writer.append(make_record(1, RecordKind::progress, {}, 0, 100)) == ERROR_INVALID_DATA);
    CHECK(writer.append(make_record(3, RecordKind::progress, {}, 0, 200)) == ERROR_INVALID_DATA);
    CHECK(writer.append(make_record(2, RecordKind::progress, {}, 0, 200)) == ERROR_SUCCESS);
    CHECK(writer.flush() == ERROR_SUCCESS);
    writer.close();

    // A duplicate sequence on disk stops the scan.
    CHECK(JournalFile::scan(path, scan) == ERROR_SUCCESS);
    const std::uint64_t append_at = scan.valid_length;
    JournalWriter duplicate;
    CHECK(duplicate.open(path, append_at, 2) == ERROR_SUCCESS);
    CHECK(duplicate.append(make_record(2, RecordKind::progress, {}, 0, 300)) == ERROR_SUCCESS);
    duplicate.close();
    CHECK(JournalFile::scan(path, scan) == ERROR_SUCCESS);
    CHECK(scan.stop_reason == CodecError::bad_sequence);
    CHECK(scan.records.size() == 2);
}

void test_queue_metadata(const TempDirectory& temp)
{
    QueueMetadata metadata;
    metadata.download_id = test_header().download_id;
    metadata.url = "https://example.test/file.bin";
    metadata.destination_directory = "C:\\Users\\test\\Downloads";
    metadata.basename = "file.bin";

    const auto encoded = encode_queue_metadata(metadata);
    CHECK(!encoded.empty());
    const auto decoded = decode_queue_metadata(encoded);
    CHECK(decoded.has_value());
    if (decoded) {
        CHECK(decoded->url == metadata.url);
        CHECK(decoded->basename == metadata.basename);
        CHECK(decoded->download_id == metadata.download_id);
    }

    auto corrupt = encoded;
    corrupt[12] ^= std::byte{1};
    CHECK(!decode_queue_metadata(corrupt).has_value());
    CHECK(!decode_queue_metadata(std::span<const std::byte>(encoded.data(), encoded.size() - 1))
               .has_value());

    const std::wstring path = temp.file(L"queue.meta");
    CHECK(write_queue_metadata(path, metadata) == ERROR_SUCCESS);
    CHECK(has_owner_only_acl(path));
    QueueMetadata loaded;
    CHECK(read_queue_metadata(path, loaded) == ERROR_SUCCESS);
    CHECK(loaded.basename == metadata.basename);
}

RecoveryInputs base_inputs(const TempDirectory& temp)
{
    (void)temp;
    RecoveryInputs inputs;
    inputs.queue.download_id = test_header().download_id;
    inputs.queue.url = "https://example.test/file.bin";
    inputs.queue.basename = "file.bin";
    inputs.queue.destination_directory = "C:\\Downloads";

    const std::wstring path = L"memory";
    (void)path;
    inputs.journal.header = test_header();
    inputs.journal.records = representative_records();
    inputs.journal.last_sequence = 8;
    inputs.journal.valid_length = 500;
    inputs.journal.file_length = 500;

    inputs.files.staging_exists = true;
    inputs.files.staging_size = 4096;
    return inputs;
}

void test_recovery_matrix()
{
    const TempDirectory temp;

    {
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = {make_record(1, RecordKind::progress, {}, 0, 1024),
                                  make_record(2, RecordKind::progress, {}, 0, 2048)};
        inputs.files.staging_size = 4096;
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::resume);
        CHECK(plan.durable_frontier == 2048);
    }

    {
        // Staging is shorter than the journal claims: clamp, never fabricate.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = {make_record(1, RecordKind::progress, {}, 0, 3000)};
        inputs.files.staging_size = 1000;
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::resume);
        CHECK(plan.durable_frontier == 1000);
    }

    {
        // Identity changed: clean restart, no mixing.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = {make_record(1, RecordKind::progress, {}, 0, 100)};
        inputs.identity = IdentityProbeStatus::changed;
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::restart_clean);
    }

    {
        // VERIFIED + staging present + final absent: retry placement.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = representative_records();
        inputs.files.final_exists = false;
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::placement_retry);
        CHECK(plan.final_basename == "file.bin");
        CHECK(!plan.requires_new_name);
    }

    {
        // VERIFIED + staging present + final present: new name required.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = representative_records();
        inputs.files.final_exists = true;
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::placement_retry);
        CHECK(plan.requires_new_name);
    }

    {
        // VERIFIED + staging missing + final matches: complete.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = representative_records();
        inputs.files.staging_exists = false;
        inputs.files.final_exists = true;
        inputs.files.final_size = 4096;
        inputs.files.final_sha256 = apply_records(representative_records()).verified.sha256;
        inputs.files.final_sha256_valid = true;
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::placement_complete);
    }

    {
        // VERIFIED + staging missing + final digest differs: conflict.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = representative_records();
        inputs.files.staging_exists = false;
        inputs.files.final_exists = true;
        inputs.files.final_size = 4096;
        inputs.files.final_sha256_valid = true; // wrong digest (all zero)
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::conflict);
    }

    {
        // VERIFIED + both missing: failed, journal kept.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.journal.records = representative_records();
        inputs.files.staging_exists = false;
        inputs.files.final_exists = false;
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::failed);
    }

    {
        // Queue/journal ID mismatch: quarantine.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.queue.download_id[0] ^= std::byte{0xff};
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::quarantine);
    }

    {
        // URL hash mismatch: quarantine.
        RecoveryInputs inputs = base_inputs(temp);
        inputs.queue_url_sha256_valid = true; // zero hash != identity's hash
        const RecoveryPlan plan = plan_recovery(inputs);
        CHECK(plan.action == RecoveryAction::quarantine);
    }
}

void test_compaction(const TempDirectory& temp)
{
    const std::wstring path = temp.file(L"compact.jnl");
    const auto header_bytes = encode_header(test_header());
    std::vector<std::byte> journal(header_bytes.begin(), header_bytes.end());
    for (const JournalRecord& record : representative_records()) {
        const auto encoded = encode_record(record);
        journal.insert(journal.end(), encoded.begin(), encoded.end());
    }
    write_file(path, journal);

    JournalScan scan;
    CHECK(JournalFile::scan(path, scan) == ERROR_SUCCESS);
    RecoveredState before = apply_records(scan.records);

    RecoveredState state;
    JournalHeader header;
    const std::vector<JournalRecord> compacted = compact_journal(scan, state, header);
    CHECK(JournalFile::rewrite(path, header, compacted) == ERROR_SUCCESS);

    JournalScan rescan;
    CHECK(JournalFile::scan(path, rescan) == ERROR_SUCCESS);
    CHECK(!rescan.torn_tail);
    const RecoveredState after = apply_records(rescan.records);

    CHECK(before.durable_frontier == after.durable_frontier);
    CHECK(before.has_verified == after.has_verified);
    CHECK(before.verified.sha256 == after.verified.sha256);
    CHECK(before.place_intent_name == after.place_intent_name);
    CHECK(before.placed_name == after.placed_name);
    CHECK(before.block_prefixes == after.block_prefixes);
}

} // namespace

int main()
{
    const TempDirectory temp;
    const auto section = [](const char* name) {
        std::printf("== %s\n", name);
        std::fflush(stdout);
    };
    section("crc");
    test_crc();
    section("header");
    test_header_codec();
    section("record");
    test_record_codec();
    section("truncation");
    test_truncation_sweep(temp);
    section("corruption");
    test_corruption_sweep(temp);
    section("sequence");
    test_sequence_validation(temp);
    section("queue");
    test_queue_metadata(temp);
    section("recovery");
    test_recovery_matrix();
    section("compaction");
    test_compaction(temp);
    return zeyqen::test::failures == 0 ? 0 : 1;
}
