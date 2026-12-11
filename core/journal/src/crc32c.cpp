#include <zeyqen/journal/crc32c.h>

#include <array>

namespace zeyqen::journal {
namespace {

constexpr std::uint32_t kPolynomial = 0x82F63B78u;

constexpr std::array<std::uint32_t, 256> make_table()
{
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t value = i;
        for (int bit = 0; bit < 8; ++bit) {
            value = (value & 1) ? (value >> 1) ^ kPolynomial : value >> 1;
        }
        table[i] = value;
    }
    return table;
}

constexpr std::array<std::uint32_t, 256> kTable = make_table();

} // namespace

std::uint32_t crc32c(std::uint32_t seed, std::span<const std::byte> data) noexcept
{
    std::uint32_t value = seed ^ 0xFFFFFFFFu;
    for (const std::byte byte : data) {
        value = kTable[(value ^ static_cast<std::uint32_t>(byte)) & 0xffu] ^ (value >> 8);
    }
    return value ^ 0xFFFFFFFFu;
}

std::uint32_t crc32c(std::span<const std::byte> data) noexcept
{
    return crc32c(0, data);
}

} // namespace zeyqen::journal
