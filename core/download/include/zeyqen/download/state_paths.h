#pragma once

#include <windows.h>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace zeyqen::download {

using DownloadId = std::array<std::byte, 16>;

// 16 random bytes from the OS CSPRNG.
[[nodiscard]] DownloadId generate_download_id() noexcept;
[[nodiscard]] std::string download_id_to_string(const DownloadId& id);
[[nodiscard]] bool download_id_from_string(const std::string& text, DownloadId& id) noexcept;

// %LOCALAPPDATA%\ZEYQEN\state
[[nodiscard]] std::wstring state_root();
// Per-download state directory and the fixed files inside it.
[[nodiscard]] std::wstring download_state_directory(const DownloadId& id);
struct DownloadPaths {
    std::wstring directory;
    std::wstring queue_metadata;
    std::wstring journal;
    std::wstring staging;
};
[[nodiscard]] DownloadPaths download_paths(const DownloadId& id);
[[nodiscard]] DWORD ensure_download_directory(const DownloadId& id) noexcept;
// Creates a directory and its parents (idempotent).
[[nodiscard]] DWORD ensure_directory(const std::wstring& path) noexcept;

// Staging lives on the destination volume so final placement is a
// same-volume, no-replace move rather than a cross-volume copy.
[[nodiscard]] std::wstring staging_path(const std::wstring& destination_directory,
                                       const DownloadId& id);

// All download IDs found in the state root (directories with a queue file).
[[nodiscard]] std::vector<DownloadId> list_download_ids() noexcept;

} // namespace zeyqen::download
