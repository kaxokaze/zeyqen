#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace zeyqen::storage {

// Capabilities of the volume holding a path.
struct VolumeInfo {
    std::wstring filesystem;        // "NTFS", "exFAT", ...
    std::wstring mount_point;        // volume root, e.g. "C:\\"
    DWORD filesystem_flags = 0;      // FILE_SUPPORTS_SPARSE_FILES, ...
    bool sparse_supported = false;   // filesystem advertises sparse files
    DWORD sector_size = 0;
    std::uint64_t total_bytes = 0;
    std::uint64_t free_bytes = 0;
};

// Probes the volume containing `path` (an existing file or directory).
// Returns ERROR_SUCCESS or a Win32 error code.
[[nodiscard]] DWORD probe_volume(const std::wstring& path, VolumeInfo& info) noexcept;

// True when both paths live on the same volume (same mount point).
[[nodiscard]] bool same_volume(const std::wstring& a, const std::wstring& b) noexcept;

} // namespace zeyqen::storage
