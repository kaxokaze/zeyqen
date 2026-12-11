#pragma once

#include <string>
#include <string_view>

namespace zeyqen::platform {

// UTF-8 to UTF-16 (Windows wide). Invalid input yields an empty string.
std::wstring utf8_to_wide(std::string_view text);

// UTF-16 to UTF-8. Invalid input is replaced by U+FFFD.
std::string wide_to_utf8(std::wstring_view text);

} // namespace zeyqen::platform
