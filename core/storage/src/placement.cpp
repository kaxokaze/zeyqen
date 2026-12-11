#include <zeyqen/storage/placement.h>

#include <zeyqen/storage/volume_probe.h>

namespace zeyqen::storage {
namespace {

std::wstring join(const std::wstring& directory, const std::wstring& name)
{
    if (directory.empty()) return name;
    std::wstring out = directory;
    if (out.back() != L'\\' && out.back() != L'/') out.push_back(L'\\');
    out += name;
    return out;
}

} // namespace

std::wstring numbered_basename(const std::wstring& name, unsigned index)
{
    const std::size_t dot = name.find_last_of(L'.');
    const std::wstring suffix = std::to_wstring(index);
    if (dot == std::wstring::npos || dot == 0) return name + L" (" + suffix + L")";
    return name.substr(0, dot) + L" (" + suffix + L")" + name.substr(dot);
}

DWORD place_exact(const std::wstring& staging_path, const std::wstring& final_path) noexcept
{
    if (MoveFileExW(staging_path.c_str(), final_path.c_str(), MOVEFILE_WRITE_THROUGH)) {
        return ERROR_SUCCESS;
    }
    return GetLastError();
}

DWORD place_no_overwrite(const std::wstring& staging_path, const std::wstring& directory,
                         const std::wstring& preferred_name, PlacementResult& result) noexcept
{
    result = {};
    if (staging_path.empty() || directory.empty() || preferred_name.empty()) {
        return ERROR_INVALID_PARAMETER;
    }
    if (!same_volume(staging_path, directory)) return ERROR_NOT_SAME_DEVICE;

    constexpr unsigned kMaxAttempts = 10000;
    for (unsigned index = 0; index < kMaxAttempts; ++index) {
        const std::wstring candidate =
            join(directory, index == 0 ? preferred_name : numbered_basename(preferred_name, index));
        if (MoveFileExW(staging_path.c_str(), candidate.c_str(), MOVEFILE_WRITE_THROUGH)) {
            result.final_path = candidate;
            return ERROR_SUCCESS;
        }
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) return error;
    }
    return ERROR_ALREADY_EXISTS;
}

} // namespace zeyqen::storage
