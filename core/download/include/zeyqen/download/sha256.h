#pragma once

#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace zeyqen::download {

using Sha256Digest = std::array<std::byte, 32>;

// Incremental SHA-256 through CNG (BCrypt).
class Sha256 {
public:
    Sha256() noexcept;
    ~Sha256();

    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;

    [[nodiscard]] bool valid() const noexcept { return hash_ != nullptr; }
    void update(std::span<const std::byte> data) noexcept;
    // Finishes the hash. The object must not be updated afterwards.
    [[nodiscard]] Sha256Digest finish() noexcept;

private:
    BCRYPT_ALG_HANDLE algorithm_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
    std::vector<std::byte> object_;
};

// Hashes a file in bounded chunks. Returns ERROR_SUCCESS or a Win32 error.
[[nodiscard]] DWORD sha256_file(const std::wstring& path, Sha256Digest& digest,
                               std::uint64_t& bytes_hashed) noexcept;

} // namespace zeyqen::download
