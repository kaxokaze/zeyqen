#include <zeyqen/storage/volume_probe.h>

#include <vector>

namespace zeyqen::storage {
namespace {

DWORD volume_root(const std::wstring& path, std::wstring& root) noexcept
{
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        if (GetVolumePathNameW(path.c_str(), buffer.data(), static_cast<DWORD>(buffer.size()))) {
            root.assign(buffer.data());
            return ERROR_SUCCESS;
        }
        const DWORD error = GetLastError();
        if (error != ERROR_FILENAME_EXCED_RANGE) return error;
        buffer.resize(buffer.size() * 2);
    }
}

} // namespace

DWORD probe_volume(const std::wstring& path, VolumeInfo& info) noexcept
{
    info = {};
    std::wstring root;
    DWORD error = volume_root(path, root);
    if (error != ERROR_SUCCESS) return error;
    info.mount_point = root;

    std::vector<wchar_t> filesystem(MAX_PATH);
    DWORD flags = 0;
    if (!GetVolumeInformationW(root.c_str(), nullptr, 0, nullptr, nullptr, &flags,
                               filesystem.data(), static_cast<DWORD>(filesystem.size()))) {
        return GetLastError();
    }
    info.filesystem = filesystem.data();
    info.filesystem_flags = flags;
    info.sparse_supported = (flags & FILE_SUPPORTS_SPARSE_FILES) != 0;

    DWORD sectors_per_cluster = 0;
    DWORD bytes_per_sector = 0;
    DWORD free_clusters = 0;
    DWORD total_clusters = 0;
    if (GetDiskFreeSpaceW(root.c_str(), &sectors_per_cluster, &bytes_per_sector, &free_clusters,
                          &total_clusters)) {
        info.sector_size = bytes_per_sector;
    }

    ULARGE_INTEGER free_available{};
    ULARGE_INTEGER total{};
    ULARGE_INTEGER free_total{};
    if (GetDiskFreeSpaceExW(root.c_str(), &free_available, &total, &free_total)) {
        info.total_bytes = total.QuadPart;
        info.free_bytes = free_available.QuadPart;
    }
    return ERROR_SUCCESS;
}

bool same_volume(const std::wstring& a, const std::wstring& b) noexcept
{
    std::wstring root_a;
    std::wstring root_b;
    if (volume_root(a, root_a) != ERROR_SUCCESS) return false;
    if (volume_root(b, root_b) != ERROR_SUCCESS) return false;
    if (root_a.size() != root_b.size()) return false;
    for (std::size_t i = 0; i < root_a.size(); ++i) {
        wchar_t ca = root_a[i];
        wchar_t cb = root_b[i];
        if (ca >= L'a' && ca <= L'z') ca = static_cast<wchar_t>(ca - L'a' + L'A');
        if (cb >= L'a' && cb <= L'z') cb = static_cast<wchar_t>(cb - L'a' + L'A');
        if (ca != cb) return false;
    }
    return true;
}

} // namespace zeyqen::storage
