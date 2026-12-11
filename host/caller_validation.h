#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace zeyqen::host {

// Chromium passes the calling extension origin as a command-line argument,
// e.g. "chrome-extension://<id>/". Firefox validates through the host
// manifest's allowed_extensions and passes no origin.
//
// The host fails closed: an empty allowlist or a malformed origin is rejected.
[[nodiscard]] bool is_allowed_origin(std::string_view origin,
                                    const std::vector<std::string>& allowed) noexcept;

// Parses "chrome-extension://<id>/" (32 lowercase a-p characters). Returns the
// extension ID or an empty string.
[[nodiscard]] std::string extension_id_from_origin(std::string_view origin) noexcept;

} // namespace zeyqen::host
