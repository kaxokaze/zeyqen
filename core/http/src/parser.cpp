#include <zeyqen/http/parser.h>

#include <algorithm>
#include <charconv>
#include <optional>
#include <string_view>

namespace zeyqen::http {
namespace {

constexpr std::size_t kNotFound = static_cast<std::size_t>(-1);

char as_char(std::byte value) noexcept
{
    return static_cast<char>(value);
}

std::string_view as_view(std::span<const std::byte> bytes) noexcept
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

bool is_token_char(char c) noexcept
{
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return true;
    switch (c) {
    case '!': case '#': case '$': case '%': case '&': case '\'': case '*': case '+':
    case '-': case '.': case '^': case '_': case '`': case '|': case '~':
        return true;
    default:
        return false;
    }
}

bool is_ows(char c) noexcept
{
    return c == ' ' || c == '\t';
}

std::string_view trim_ows(std::string_view value) noexcept
{
    while (!value.empty() && is_ows(value.front())) value.remove_prefix(1);
    while (!value.empty() && is_ows(value.back())) value.remove_suffix(1);
    return value;
}

char lower(char c) noexcept
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

bool equals_ignore_case(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lower(a[i]) != lower(b[i])) return false;
    }
    return true;
}

bool has_invalid_value_char(char c) noexcept
{
    const unsigned char value = static_cast<unsigned char>(c);
    if (value == 0x09) return false;
    return value < 0x20 || value == 0x7f;
}

std::optional<std::uint64_t> parse_decimal(std::string_view text) noexcept
{
    if (text.empty()) return std::nullopt;
    std::uint64_t value = 0;
    const auto [pointer, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || pointer != text.data() + text.size()) return std::nullopt;
    return value;
}

std::size_t find_crlf(const std::vector<std::byte>& buffer, std::size_t from) noexcept
{
    for (std::size_t i = from; i + 1 < buffer.size(); ++i) {
        if (buffer[i] == std::byte{'\r'} && buffer[i + 1] == std::byte{'\n'}) return i;
    }
    return kNotFound;
}

} // namespace

const Header* HttpResponseHead::find(std::string_view name) const noexcept
{
    for (const Header& header : headers) {
        if (equals_ignore_case(header.name, name)) return &header;
    }
    return nullptr;
}

std::span<const std::byte> HttpResponseParser::remainder() const noexcept
{
    if (state_ != State::done || cursor_ > buffer_.size()) return {};
    return std::span<const std::byte>(buffer_.data() + cursor_, buffer_.size() - cursor_);
}

void HttpResponseParser::reset() noexcept
{
    state_ = State::status_line;
    buffer_.clear();
    cursor_ = 0;
    head_ = {};
    body_plan_ = {};
}

FeedResult HttpResponseParser::feed(std::span<const std::byte> input, bool eof)
{
    FeedResult result;
    if (state_ == State::done) {
        result.state = ParseState::complete;
        return result;
    }
    if (state_ == State::failed) {
        result.state = ParseState::malformed;
        return result;
    }

    constexpr std::size_t kBufferLimit = kMaxStatusLine + kMaxHeaderBlock;
    std::size_t consumed = 0;
    while (consumed < input.size() && state_ != State::done && state_ != State::failed) {
        if (buffer_.size() >= kBufferLimit) {
            fail();
            break;
        }
        const std::size_t take = std::min(kBufferLimit - buffer_.size(), input.size() - consumed);
        buffer_.insert(buffer_.end(), input.begin() + static_cast<std::ptrdiff_t>(consumed),
                       input.begin() + static_cast<std::ptrdiff_t>(consumed + take));
        consumed += take;
        parse_available();
    }

    if (state_ == State::done) {
        result.state = ParseState::complete;
    } else if (state_ == State::failed) {
        result.state = ParseState::malformed;
    } else if (eof) {
        fail();
        result.state = ParseState::malformed;
    } else {
        result.state = ParseState::need_more;
    }
    result.consumed = consumed;
    return result;
}

void HttpResponseParser::parse_available() noexcept
{
    while (state_ == State::status_line || state_ == State::headers) {
        const std::size_t end = find_crlf(buffer_, cursor_);
        if (end == kNotFound) {
            const std::size_t pending = buffer_.size() - cursor_;
            if (state_ == State::status_line && pending > kMaxStatusLine) {
                fail();
            } else if (state_ == State::headers && pending > kMaxHeaderBlock) {
                fail();
            }
            return;
        }

        const auto line = std::span<const std::byte>(buffer_.data() + cursor_, end - cursor_);
        cursor_ = end + 2;

        if (state_ == State::status_line) {
            if (!parse_status_line(line)) {
                fail();
                return;
            }
            state_ = State::headers;
            continue;
        }

        if (line.empty()) {
            if (!finalize_head()) {
                fail();
                return;
            }
            state_ = State::done;
            return;
        }
        if (!parse_header_line(line)) {
            fail();
            return;
        }
    }
}

bool HttpResponseParser::parse_status_line(std::span<const std::byte> line) noexcept
{
    const std::string_view text = as_view(line);
    if (text.size() < 12) return false;
    if (text.substr(0, 7) != "HTTP/1.") return false;
    const char minor = text[7];
    if (minor < '0' || minor > '9') return false;
    if (text[8] != ' ') return false;
    if (text[9] < '1' || text[9] > '5') return false;
    if (text[10] < '0' || text[10] > '9' || text[11] < '0' || text[11] > '9') return false;
    if (text.size() > 12 && text[12] != ' ') return false;

    head_.major_version = 1;
    head_.minor_version = minor - '0';
    head_.status = (text[9] - '0') * 100 + (text[10] - '0') * 10 + (text[11] - '0');
    head_.reason = text.size() > 13 ? std::string(text.substr(13)) : std::string();
    return true;
}

bool HttpResponseParser::parse_header_line(std::span<const std::byte> line) noexcept
{
    const std::string_view text = as_view(line);
    if (text.empty()) return false;
    if (is_ows(text.front())) return false; // obsolete line folding

    const std::size_t colon = text.find(':');
    if (colon == std::string_view::npos || colon == 0) return false;

    const std::string_view name = text.substr(0, colon);
    for (const char c : name) {
        if (!is_token_char(c)) return false;
    }

    std::string_view value = text.substr(colon + 1);
    for (const char c : value) {
        if (has_invalid_value_char(c)) return false;
    }
    value = trim_ows(value);

    if (head_.headers.size() >= kMaxHeaders) return false;
    head_.headers.push_back({std::string(name), std::string(value)});
    return true;
}

bool HttpResponseParser::finalize_head() noexcept
{
    bool has_length = false;
    std::uint64_t length = 0;
    bool has_transfer = false;
    bool transfer_chunked = false;

    for (const Header& header : head_.headers) {
        if (equals_ignore_case(header.name, "content-length")) {
            const auto parsed = parse_decimal(header.value);
            if (!parsed) return false;
            if (has_length && *parsed != length) return false;
            has_length = true;
            length = *parsed;
        } else if (equals_ignore_case(header.name, "transfer-encoding")) {
            has_transfer = true;
            std::string_view rest = header.value;
            while (!rest.empty()) {
                const std::size_t comma = rest.find(',');
                const std::string_view token = trim_ows(rest.substr(0, comma));
                if (!token.empty()) {
                    std::string lowered(token);
                    for (char& c : lowered) c = lower(c);
                    if (lowered == "chunked") {
                        transfer_chunked = true;
                    } else {
                        // Only chunked transfer coding is supported in v1.0.
                        return false;
                    }
                }
                if (comma == std::string_view::npos) break;
                rest = rest.substr(comma + 1);
            }
        }
    }

    // Both framings present is a request-smuggling shape; reject it.
    if (has_transfer && has_length) return false;

    const bool no_body =
        (head_.status >= 100 && head_.status < 200) || head_.status == 204 || head_.status == 304;
    if (no_body) {
        body_plan_ = {};
        return true;
    }

    if (has_transfer) {
        if (!transfer_chunked) return false;
        body_plan_.framing = BodyFraming::chunked;
    } else if (has_length) {
        body_plan_.framing = BodyFraming::content_length;
        body_plan_.content_length = length;
    } else {
        // No framing: body runs until the connection closes.
        body_plan_.framing = BodyFraming::none;
    }
    return true;
}

void HttpResponseParser::fail() noexcept
{
    state_ = State::failed;
}

} // namespace zeyqen::http
