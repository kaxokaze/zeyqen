#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace zeyqen::http {

struct Header {
    std::string name;
    std::string value;
};

struct HttpResponseHead {
    int major_version = 1;
    int minor_version = 1;
    int status = 0;
    std::string reason;
    std::vector<Header> headers;

    // Case-insensitive header lookup. Returns nullptr when absent.
    [[nodiscard]] const Header* find(std::string_view name) const noexcept;
};

// How the response body is delimited.
enum class BodyFraming {
    none,
    content_length,
    chunked,
};

struct BodyPlan {
    BodyFraming framing = BodyFraming::none;
    std::uint64_t content_length = 0;
};

} // namespace zeyqen::http
