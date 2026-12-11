#pragma once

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

} // namespace zeyqen::test

#define CHECK(expr) zeyqen::test::check((expr), #expr, __FILE__, __LINE__)
