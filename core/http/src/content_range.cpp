#include <zeyqen/http/content_range.h>

#include <charconv>

namespace zeyqen::http {
namespace {

std::optional<std::uint64_t> decimal(std::string_view text) noexcept
{
    if (text.empty()) return std::nullopt;
    std::uint64_t value = 0;
    const auto [pointer, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || pointer != text.data() + text.size()) return std::nullopt;
    return value;
}

bool is_bytes_unit(std::string_view text) noexcept
{
    if (text.size() != 5) return false;
    constexpr std::string_view kBytes = "bytes";
    for (std::size_t i = 0; i < 5; ++i) {
        char c = text[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        if (c != kBytes[i]) return false;
    }
    return true;
}

} // namespace

std::optional<ContentRange> parse_content_range(std::string_view value) noexcept
{
    if (value.size() < 7) return std::nullopt;
    if (!is_bytes_unit(value.substr(0, 5))) return std::nullopt;
    if (value[5] != ' ') return std::nullopt;

    const std::string_view rest = value.substr(6);
    const std::size_t slash = rest.find('/');
    if (slash == std::string_view::npos) return std::nullopt;

    const std::string_view range_text = rest.substr(0, slash);
    const std::string_view total_text = rest.substr(slash + 1);

    ContentRange out;
    if (total_text != "*") {
        const auto total = decimal(total_text);
        if (!total) return std::nullopt;
        out.total = *total;
        out.total_known = true;
    }

    if (range_text == "*") {
        if (!out.total_known) return std::nullopt;
        out.unsatisfied = true;
        return out;
    }

    const std::size_t dash = range_text.find('-');
    if (dash == std::string_view::npos) return std::nullopt;
    const auto first = decimal(range_text.substr(0, dash));
    const auto last = decimal(range_text.substr(dash + 1));
    if (!first || !last) return std::nullopt;
    if (*first > *last) return std::nullopt;
    if (out.total_known && (*last >= out.total || *first >= out.total)) return std::nullopt;

    out.first = *first;
    out.last = *last;
    return out;
}

} // namespace zeyqen::http
