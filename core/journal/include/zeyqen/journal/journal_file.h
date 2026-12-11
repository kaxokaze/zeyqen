#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include <zeyqen/journal/journal_codec.h>

namespace zeyqen::journal {

inline constexpr std::uint64_t kMaxJournalBytes = 64ull * 1024 * 1024;

struct JournalScan {
    JournalHeader header;
    std::vector<JournalRecord> records;
    std::uint64_t valid_length = 0; // header + validated records
    std::uint64_t file_length = 0;
    bool torn_tail = false;
    CodecError stop_reason = CodecError::none;
    std::uint64_t last_sequence = 0;
};

// On-disk journal operations. The codec is independent of engine state; this
// layer owns file sequencing only.
class JournalFile {
public:
    // Creates (truncating) the journal with a header and flushes it.
    [[nodiscard]] static DWORD create(const std::wstring& path,
                                     const JournalHeader& header) noexcept;
    // Reads and validates the journal. A torn tail is reported, not fatal.
    [[nodiscard]] static DWORD scan(const std::wstring& path, JournalScan& result) noexcept;
    // Truncates the file to a validated length.
    [[nodiscard]] static DWORD truncate(const std::wstring& path, std::uint64_t length) noexcept;
    // Writes a compacted journal to a temp file, flushes it and atomically
    // replaces the original (same directory).
    [[nodiscard]] static DWORD rewrite(const std::wstring& path, const JournalHeader& header,
                                      const std::vector<JournalRecord>& records) noexcept;
};

// Append-only writer. One owner; not thread-safe.
class JournalWriter {
public:
    JournalWriter() noexcept = default;
    ~JournalWriter() { close(); }

    JournalWriter(const JournalWriter&) = delete;
    JournalWriter& operator=(const JournalWriter&) = delete;

    [[nodiscard]] DWORD open(const std::wstring& path, std::uint64_t append_offset,
                             std::uint64_t next_sequence) noexcept;
    // The record's sequence must equal next_sequence().
    [[nodiscard]] DWORD append(const JournalRecord& record) noexcept;
    // Flushes the journal to disk. Call from a durability worker.
    [[nodiscard]] DWORD flush() noexcept;
    void close() noexcept;

    [[nodiscard]] std::uint64_t next_sequence() const noexcept { return next_sequence_; }

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    std::uint64_t next_sequence_ = 1;
};

} // namespace zeyqen::journal
