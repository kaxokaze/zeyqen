#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace zeyqen::http {

// Parsed Content-Range: "bytes first-last/total", "bytes */total".
struct ContentRange {
    std::uint64_t first = 0;
    std::uint64_t last = 0;
    std::uint64_t total = 0;
    bool total_known = false;
    bool unsatisfied = false; // the "*/total" form
};

// Strict grammar, overflow-checked. Returns nullopt when malformed or
// internally inconsistent (first > last, last >= total, ...).
[[nodiscard]] std::optional<ContentRange> parse_content_range(std::string_view value) noexcept;

} // namespace zeyqen::http
