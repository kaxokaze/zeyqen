#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace zeyqen::http {

// Parsed absolute http/https URL. Host is lowercase, without IPv6 brackets.
struct Url {
    std::string scheme; // "http" or "https"
    std::string host;
    std::uint16_t port = 0;
    std::string target; // path?query, always starts with '/'

    [[nodiscard]] bool secure() const noexcept { return scheme == "https"; }
    // host[:port] with brackets for IPv6, for the Host header.
    [[nodiscard]] std::string authority() const;
    // scheme://host[:port]
    [[nodiscard]] std::string origin() const;
};

// Strict absolute-URL parser. Rejects credentials, fragments are dropped,
// control characters and spaces are rejected.
[[nodiscard]] std::optional<Url> parse_url(std::string_view text) noexcept;

} // namespace zeyqen::http
