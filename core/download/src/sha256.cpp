#include <zeyqen/download/sha256.h>

#include <algorithm>

namespace zeyqen::download {

Sha256::Sha256() noexcept
{
    if (BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
        algorithm_ = nullptr;
        return;
    }
    DWORD object_length = 0;
    DWORD result_length = 0;
    if (BCryptGetProperty(algorithm_, BCRYPT_OBJECT_LENGTH,
                          reinterpret_cast<PUCHAR>(&object_length), sizeof(object_length),
                          &result_length, 0) != 0) {
        return;
    }
    object_.resize(object_length);
    if (BCryptCreateHash(algorithm_, &hash_, reinterpret_cast<PUCHAR>(object_.data()),
                         object_length, nullptr, 0, 0) != 0) {
        hash_ = nullptr;
    }
}

Sha256::~Sha256()
{
    if (hash_ != nullptr) BCryptDestroyHash(hash_);
    if (algorithm_ != nullptr) BCryptCloseAlgorithmProvider(algorithm_, 0);
}

void Sha256::update(std::span<const std::byte> data) noexcept
{
    if (hash_ == nullptr || data.empty()) return;
    BCryptHashData(hash_, reinterpret_cast<PUCHAR>(const_cast<std::byte*>(data.data())),
                   static_cast<ULONG>(data.size()), 0);
}

Sha256Digest Sha256::finish() noexcept
{
    Sha256Digest digest{};
    if (hash_ == nullptr) return digest;
    BCryptFinishHash(hash_, reinterpret_cast<PUCHAR>(digest.data()),
                     static_cast<ULONG>(digest.size()), 0);
    return digest;
}

DWORD sha256_file(const std::wstring& path, Sha256Digest& digest, std::uint64_t& bytes_hashed) noexcept
{
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();

    Sha256 hasher;
    if (!hasher.valid()) {
        CloseHandle(handle);
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    std::vector<std::byte> buffer(1 << 20);
    bytes_hashed = 0;
    DWORD error = ERROR_SUCCESS;
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(handle, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr)) {
            error = GetLastError();
            break;
        }
        if (read == 0) break;
        hasher.update(std::span<const std::byte>(buffer.data(), read));
        bytes_hashed += read;
    }
    CloseHandle(handle);
    if (error == ERROR_SUCCESS) digest = hasher.finish();
    return error;
}

} // namespace zeyqen::download
