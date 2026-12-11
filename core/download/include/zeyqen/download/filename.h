#pragma once

#include <string>
#include <string_view>

namespace zeyqen::download {

// Last path segment of a URL target, without query. Empty when the target ends
// with '/'.
[[nodiscard]] std::string basename_from_target(std::string_view target);

// Makes a filesystem-safe Windows basename: no separators, reserved characters
// or device names, no trailing dots or spaces, bounded to 255 bytes. Returns
// the fallback when nothing usable remains.
[[nodiscard]] std::string sanitize_filename(std::string_view name,
                                           std::string_view fallback = "download.bin");

} // namespace zeyqen::download
