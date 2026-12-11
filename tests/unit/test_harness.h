#pragma once

#include <cstdint>
#include <cstdio>
#include <string_view>

namespace zeyqen::test {

inline int failures = 0;

inline void check(bool condition, std::string_view expression, std::string_view file, int line)
{
    if (condition) return;
    std::fprintf(stderr, "%.*s:%d: check failed: %.*s\n", static_cast<int>(file.size()), file.data(),
                 line, static_cast<int>(expression.size()), expression.data());
    ++failures;
}

// Deterministic xorshift32 for property tests.
class Random {
public:
    explicit Random(std::uint32_t seed) : state_(seed == 0 ? 0x12345678u : seed) {}

    std::uint32_t next()
    {
        state_ = (state_ ^ (state_ << 13)) & 0xffffffffu;
        state_ = (state_ ^ (state_ >> 17)) & 0xffffffffu;
        state_ = (state_ ^ (state_ << 5)) & 0xffffffffu;
        return state_;
    }

    std::uint64_t next64()
    {
        return (static_cast<std::uint64_t>(next()) << 32) | next();
    }

    std::uint32_t below(std::uint32_t bound) { return bound == 0 ? 0 : next() % bound; }

private:
    std::uint32_t state_;
};

} // namespace zeyqen::test

#define CHECK(expr) zeyqen::test::check((expr), #expr, __FILE__, __LINE__)
