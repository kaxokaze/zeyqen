#include <zeyqen/journal/queue_metadata.h>

#include <aclapi.h>

#include <cstring>

#include <zeyqen/journal/crc32c.h>

namespace zeyqen::journal {
namespace {

constexpr std::uint16_t kVersion = 1;
constexpr std::uint16_t kQueueHeaderLength = 12;

void put_u16(std::byte* out, std::uint16_t value) noexcept
{
    out[0] = static_cast<std::byte>(value & 0xff);
    out[1] = static_cast<std::byte>((value >> 8) & 0xff);
}

void put_u32(std::byte* out, std::uint32_t value) noexcept
{
    for (int i = 0; i < 4; ++i) out[i] = static_cast<std::byte>((value >> (8 * i)) & 0xff);
}

std::uint16_t get_u16(const std::byte* in) noexcept
{
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[0]) |
                                     (static_cast<std::uint16_t>(in[1]) << 8));
}

std::uint32_t get_u32(const std::byte* in) noexcept
{
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(in[i]) << (8 * i);
    return value;
}

bool current_user_sid(std::vector<std::byte>& storage) noexcept
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    storage.resize(size);
    const bool ok = GetTokenInformation(token, TokenUser, storage.data(), size, &size) != FALSE;
    CloseHandle(token);
    return ok && !storage.empty();
}

} // namespace

std::vector<std::byte> encode_queue_metadata(const QueueMetadata& metadata)
{
    if (metadata.url.size() > kMaxUrlLength ||
        metadata.destination_directory.size() > kMaxDestinationLength ||
        metadata.basename.size() > kMaxQueueBasenameLength) {
        return {};
    }

    const std::size_t payload_length =
        16 + 12 + metadata.url.size() + metadata.destination_directory.size() +
        metadata.basename.size();
    std::vector<std::byte> out(kQueueHeaderLength + payload_length);
    out[0] = std::byte{'Z'};
    out[1] = std::byte{'M'};
    out[2] = std::byte{'Q'};
    out[3] = std::byte{'M'};
    put_u16(out.data() + 4, kVersion);
    put_u16(out.data() + 6, kQueueHeaderLength);

    std::byte* cursor = out.data() + kQueueHeaderLength;
    std::memcpy(cursor, metadata.download_id.data(), metadata.download_id.size());
    cursor += 16;
    put_u16(cursor, static_cast<std::uint16_t>(metadata.url.size()));
    put_u16(cursor + 2, 0);
    put_u16(cursor + 4, static_cast<std::uint16_t>(metadata.destination_directory.size()));
    put_u16(cursor + 6, 0);
    put_u16(cursor + 8, static_cast<std::uint16_t>(metadata.basename.size()));
    put_u16(cursor + 10, 0);
    cursor += 12;
    std::memcpy(cursor, metadata.url.data(), metadata.url.size());
    cursor += metadata.url.size();
    std::memcpy(cursor, metadata.destination_directory.data(),
                metadata.destination_directory.size());
    cursor += metadata.destination_directory.size();
    std::memcpy(cursor, metadata.basename.data(), metadata.basename.size());

    put_u32(out.data() + 8, crc32c(std::span<const std::byte>(out)));
    return out;
}

std::optional<QueueMetadata> decode_queue_metadata(std::span<const std::byte> data) noexcept
{
    if (data.size() < kQueueHeaderLength) return std::nullopt;
    if (data[0] != std::byte{'Z'} || data[1] != std::byte{'M'} || data[2] != std::byte{'Q'} ||
        data[3] != std::byte{'M'}) {
        return std::nullopt;
    }
    if (get_u16(data.data() + 4) != kVersion || get_u16(data.data() + 6) != kQueueHeaderLength) {
        return std::nullopt;
    }

    std::vector<std::byte> copy(data.begin(), data.end());
    const std::uint32_t stored = get_u32(copy.data() + 8);
    put_u32(copy.data() + 8, 0);
    if (crc32c(std::span<const std::byte>(copy)) != stored) return std::nullopt;

    if (data.size() < kQueueHeaderLength + 16 + 12) return std::nullopt;
    const std::byte* cursor = data.data() + kQueueHeaderLength;
    QueueMetadata out;
    std::memcpy(out.download_id.data(), cursor, out.download_id.size());
    cursor += 16;
    const std::size_t url_length = get_u16(cursor);
    const std::size_t destination_length = get_u16(cursor + 4);
    const std::size_t basename_length = get_u16(cursor + 8);
    if (get_u16(cursor + 2) != 0 || get_u16(cursor + 6) != 0 || get_u16(cursor + 10) != 0) {
        return std::nullopt;
    }
    cursor += 12;
    if (url_length > kMaxUrlLength || destination_length > kMaxDestinationLength ||
        basename_length > kMaxQueueBasenameLength) {
        return std::nullopt;
    }
    const std::size_t expected =
        kQueueHeaderLength + 16 + 12 + url_length + destination_length + basename_length;
    if (data.size() != expected) return std::nullopt;

    out.url.assign(reinterpret_cast<const char*>(cursor), url_length);
    cursor += url_length;
    out.destination_directory.assign(reinterpret_cast<const char*>(cursor), destination_length);
    cursor += destination_length;
    out.basename.assign(reinterpret_cast<const char*>(cursor), basename_length);
    return out;
}

bool has_owner_only_acl(const std::wstring& path) noexcept
{
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
                              nullptr, &dacl, nullptr, &descriptor) != ERROR_SUCCESS) {
        return false;
    }

    std::vector<std::byte> user_storage;
    if (!current_user_sid(user_storage)) {
        LocalFree(descriptor);
        return false;
    }
    const auto* user = reinterpret_cast<const TOKEN_USER*>(user_storage.data());

    bool ok = true;
    if (dacl == nullptr) {
        ok = false;
    } else {
        for (WORD i = 0; i < dacl->AceCount && ok; ++i) {
            void* ace = nullptr;
            if (!GetAce(dacl, i, &ace)) {
                ok = false;
                break;
            }
            const auto* header = static_cast<const ACE_HEADER*>(ace);
            if (header->AceType != ACCESS_ALLOWED_ACE_TYPE &&
                header->AceType != ACCESS_DENIED_ACE_TYPE) {
                continue;
            }
            const auto* allowed = static_cast<const ACCESS_ALLOWED_ACE*>(ace);
            const auto* sid = reinterpret_cast<const SID*>(&allowed->SidStart);
            if (EqualSid(const_cast<SID*>(sid), user->User.Sid)) continue;
            if (IsWellKnownSid(const_cast<SID*>(sid), WinLocalSystemSid)) continue;
            if (IsWellKnownSid(const_cast<SID*>(sid), WinBuiltinAdministratorsSid)) continue;
            ok = false;
        }
    }

    LocalFree(descriptor);
    return ok;
}

namespace {

DWORD apply_owner_only_acl(const std::wstring& path) noexcept
{
    std::vector<std::byte> user_storage;
    if (!current_user_sid(user_storage)) return GetLastError();
    const auto* user = reinterpret_cast<const TOKEN_USER*>(user_storage.data());

    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions = GENERIC_ALL;
    access.grfAccessMode = SET_ACCESS;
    access.grfInheritance = NO_INHERITANCE;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.TrusteeType = TRUSTEE_IS_USER;
    access.Trustee.ptstrName = const_cast<LPWSTR>(reinterpret_cast<LPCWSTR>(user->User.Sid));

    PACL acl = nullptr;
    const DWORD acl_error = SetEntriesInAclW(1, &access, nullptr, &acl);
    if (acl_error != ERROR_SUCCESS) return acl_error;

    const DWORD error = SetNamedSecurityInfoW(
        const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, acl,
        nullptr);
    LocalFree(acl);
    return error;
}

} // namespace

DWORD write_queue_metadata(const std::wstring& path, const QueueMetadata& metadata) noexcept
{
    const std::vector<std::byte> data = encode_queue_metadata(metadata);
    if (data.empty()) return ERROR_INVALID_PARAMETER;

    const std::wstring temp = path + L".tmp";
    HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();

    DWORD written = 0;
    DWORD error = ERROR_SUCCESS;
    if (!WriteFile(handle, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) ||
        written != data.size()) {
        error = GetLastError();
    } else if (!FlushFileBuffers(handle)) {
        error = GetLastError();
    }
    CloseHandle(handle);

    if (error == ERROR_SUCCESS) error = apply_owner_only_acl(temp);
    if (error == ERROR_SUCCESS &&
        !MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = GetLastError();
    }
    if (error != ERROR_SUCCESS) DeleteFileW(temp.c_str());
    return error;
}

DWORD read_queue_metadata(const std::wstring& path, QueueMetadata& metadata) noexcept
{
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size)) {
        const DWORD error = GetLastError();
        CloseHandle(handle);
        return error;
    }
    if (size.QuadPart <= 0 || size.QuadPart > static_cast<LONGLONG>(64 * 1024)) {
        CloseHandle(handle);
        return ERROR_FILE_INVALID;
    }
    std::vector<std::byte> data(static_cast<std::size_t>(size.QuadPart));
    DWORD read = 0;
    const bool ok = ReadFile(handle, data.data(), static_cast<DWORD>(data.size()), &read, nullptr);
    const DWORD read_error = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(handle);
    if (read_error != ERROR_SUCCESS) return read_error;
    data.resize(read);

    const auto decoded = decode_queue_metadata(data);
    if (!decoded) return ERROR_INVALID_DATA;
    metadata = *decoded;
    return ERROR_SUCCESS;
}

} // namespace zeyqen::journal
