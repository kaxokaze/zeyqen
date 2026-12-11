#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace zeyqen::journal {

// CRC32C (Castagnoli). "123456789" -> 0xE3069283.
[[nodiscard]] std::uint32_t crc32c(std::span<const std::byte> data) noexcept;
[[nodiscard]] std::uint32_t crc32c(std::uint32_t seed, std::span<const std::byte> data) noexcept;

} // namespace zeyqen::journal
