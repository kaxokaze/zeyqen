#include <zeyqen/http/url.h>

#include <charconv>

namespace zeyqen::http {
namespace {

bool valid_char(char c) noexcept
{
    const unsigned char value = static_cast<unsigned char>(c);
    return value > 0x20 && value != 0x7f;
}

char lower(char c) noexcept
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

} // namespace

std::string Url::authority() const
{
    std::string out;
    if (host.find(':') != std::string::npos) {
        out = "[" + host + "]";
    } else {
        out = host;
    }
    const std::uint16_t default_port = secure() ? 443 : 80;
    if (port != default_port) out += ":" + std::to_string(port);
    return out;
}

std::string Url::origin() const
{
    return scheme + "://" + authority();
}

std::optional<Url> parse_url(std::string_view text) noexcept
{
    if (text.empty()) return std::nullopt;
    for (const char c : text) {
        if (!valid_char(c)) return std::nullopt;
    }

    const std::size_t scheme_end = text.find("://");
    if (scheme_end == std::string_view::npos || scheme_end == 0) return std::nullopt;

    std::string scheme(text.substr(0, scheme_end));
    for (char& c : scheme) c = lower(c);
    if (scheme != "http" && scheme != "https") return std::nullopt;

    std::string_view rest = text.substr(scheme_end + 3);

    const std::size_t fragment = rest.find('#');
    if (fragment != std::string_view::npos) rest = rest.substr(0, fragment);

    const std::size_t authority_end = rest.find_first_of("/?");
    const std::string_view authority = rest.substr(0, authority_end);
    std::string_view target =
        authority_end == std::string_view::npos ? std::string_view() : rest.substr(authority_end);

    if (authority.empty()) return std::nullopt;
    if (authority.find('@') != std::string_view::npos) return std::nullopt; // credentials rejected

    std::string_view host;
    std::string_view port_text;
    if (authority.front() == '[') {
        const std::size_t close = authority.find(']');
        if (close == std::string_view::npos) return std::nullopt;
        host = authority.substr(1, close - 1);
        if (close + 1 < authority.size()) {
            if (authority[close + 1] != ':') return std::nullopt;
            port_text = authority.substr(close + 2);
        }
    } else {
        const std::size_t colon = authority.rfind(':');
        if (colon == std::string_view::npos) {
            host = authority;
        } else {
            host = authority.substr(0, colon);
            port_text = authority.substr(colon + 1);
        }
    }
    if (host.empty()) return std::nullopt;

    Url url;
    url.scheme = scheme;
    url.host = std::string(host);
    for (char& c : url.host) c = lower(c);

    if (port_text.empty()) {
        url.port = url.secure() ? 443 : 80;
    } else {
        std::uint32_t value = 0;
        const auto [pointer, error] =
            std::from_chars(port_text.data(), port_text.data() + port_text.size(), value);
        if (error != std::errc{} || pointer != port_text.data() + port_text.size()) {
            return std::nullopt;
        }
        if (value == 0 || value > 65535) return std::nullopt;
        url.port = static_cast<std::uint16_t>(value);
    }

    if (target.empty()) {
        url.target = "/";
    } else if (target.front() == '?') {
        url.target = "/" + std::string(target);
    } else {
        url.target = std::string(target);
    }
    return url;
}

} // namespace zeyqen::http
