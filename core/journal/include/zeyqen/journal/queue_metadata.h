#pragma once

#include <windows.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <zeyqen/journal/journal_record.h>

namespace zeyqen::journal {

// Durable per-download metadata that the journal intentionally does not hold:
// the URL and the trusted destination. Never contains cookies, Authorization
// headers or proxy credentials.
struct QueueMetadata {
    DownloadId download_id{};
    std::string url; // without embedded username/password
    std::string destination_directory;
    std::string basename;
};

inline constexpr std::size_t kMaxUrlLength = 8 * 1024;
inline constexpr std::size_t kMaxDestinationLength = 32767;
inline constexpr std::size_t kMaxQueueBasenameLength = 255;

[[nodiscard]] std::vector<std::byte> encode_queue_metadata(const QueueMetadata& metadata);
[[nodiscard]] std::optional<QueueMetadata> decode_queue_metadata(
    std::span<const std::byte> data) noexcept;

// Writes a temp file in the same directory, flushes it, applies an owner-only
// DACL and atomically replaces the target.
[[nodiscard]] DWORD write_queue_metadata(const std::wstring& path,
                                        const QueueMetadata& metadata) noexcept;
[[nodiscard]] DWORD read_queue_metadata(const std::wstring& path, QueueMetadata& metadata) noexcept;

// True when the file DACL grants access only to the current user, SYSTEM or
// Administrators (inheritance is ignored; every ACE is checked).
[[nodiscard]] bool has_owner_only_acl(const std::wstring& path) noexcept;

} // namespace zeyqen::journal
