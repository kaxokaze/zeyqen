#include <zeyqen/download/state_paths.h>

#include <bcrypt.h>

#include <vector>

namespace zeyqen::download {
namespace {

std::wstring join(const std::wstring& directory, const std::wstring& name)
{
    if (directory.empty()) return name;
    std::wstring out = directory;
    if (out.back() != L'\\' && out.back() != L'/') out.push_back(L'\\');
    out += name;
    return out;
}

DWORD create_directory_recursive(const std::wstring& path) noexcept
{
    if (path.empty()) return ERROR_INVALID_PARAMETER;
    if (CreateDirectoryW(path.c_str(), nullptr)) return ERROR_SUCCESS;
    const DWORD error = GetLastError();
    if (error == ERROR_ALREADY_EXISTS) return ERROR_SUCCESS;
    if (error != ERROR_PATH_NOT_FOUND) return error;
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos || slash == 0) return error;
    const DWORD parent = create_directory_recursive(path.substr(0, slash));
    if (parent != ERROR_SUCCESS) return parent;
    if (CreateDirectoryW(path.c_str(), nullptr)) return ERROR_SUCCESS;
    return GetLastError() == ERROR_ALREADY_EXISTS ? ERROR_SUCCESS : GetLastError();
}

} // namespace

DownloadId generate_download_id() noexcept
{
    DownloadId id{};
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(id.data()),
                        static_cast<ULONG>(id.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        id.fill(std::byte{0});
    }
    return id;
}

std::string download_id_to_string(const DownloadId& id)
{
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(32);
    for (const std::byte value : id) {
        const unsigned int byte = static_cast<unsigned int>(value);
        out.push_back(kHex[(byte >> 4) & 0xf]);
        out.push_back(kHex[byte & 0xf]);
    }
    return out;
}

bool download_id_from_string(const std::string& text, DownloadId& id) noexcept
{
    if (text.size() != 32) return false;
    const auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < 16; ++i) {
        const int high = hex(text[i * 2]);
        const int low = hex(text[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        id[i] = static_cast<std::byte>((high << 4) | low);
    }
    return true;
}

std::wstring state_root()
{
    std::vector<wchar_t> buffer(MAX_PATH);
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer.data(),
                                           static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) return L".\\ZEYQEN\\state";
    return std::wstring(buffer.data(), length) + L"\\ZEYQEN\\state";
}

std::wstring download_state_directory(const DownloadId& id)
{
    const std::string name = download_id_to_string(id);
    return join(state_root(), std::wstring(name.begin(), name.end()));
}

DownloadPaths download_paths(const DownloadId& id)
{
    DownloadPaths paths;
    paths.directory = download_state_directory(id);
    paths.queue_metadata = join(paths.directory, L"queue.meta");
    paths.journal = join(paths.directory, L"data.jnl");
    paths.staging = join(paths.directory, L"staging.bin");
    return paths;
}

DWORD ensure_download_directory(const DownloadId& id) noexcept
{
    return create_directory_recursive(download_state_directory(id));
}

DWORD ensure_directory(const std::wstring& path) noexcept
{
    return create_directory_recursive(path);
}

std::wstring staging_path(const std::wstring& destination_directory, const DownloadId& id)
{
    const std::string name = download_id_to_string(id);
    return join(destination_directory, std::wstring(L".zeyqen-") + std::wstring(name.begin(), name.end()) + L".part");
}

std::vector<DownloadId> list_download_ids() noexcept
{
    std::vector<DownloadId> ids;
    const std::wstring root = state_root();
    const std::wstring pattern = root + L"\\*";
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return ids;
    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        const std::wstring name = data.cFileName;
        if (name == L"." || name == L"..") continue;
        std::string narrow;
        narrow.reserve(name.size());
        bool ascii = true;
        for (const wchar_t c : name) {
            if (c > 0x7f) {
                ascii = false;
                break;
            }
            narrow.push_back(static_cast<char>(c));
        }
        if (!ascii) continue;
        DownloadId id{};
        if (download_id_from_string(narrow, id)) ids.push_back(id);
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return ids;
}

} // namespace zeyqen::download
