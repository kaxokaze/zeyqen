#pragma once

#include <string_view>

namespace zeyqen::common {

inline constexpr std::string_view kProductName = "ZEYQEN";
inline constexpr std::string_view kVersion = "0.1.0";

// "ZEYQEN 0.1.0"
std::string_view version_string() noexcept;

// "0.1.0+<commit> <config> <compiler>"
std::string_view build_info() noexcept;

} // namespace zeyqen::common
