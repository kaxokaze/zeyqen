#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <zeyqen/http/response_head.h>

namespace zeyqen::http {

enum class ParseState {
    need_more,
    complete,
    malformed,
};

struct FeedResult {
    ParseState state = ParseState::need_more;
    // Input bytes taken by the parser. Once complete, the rest of the input
    // was not consumed and belongs to the body.
    std::size_t consumed = 0;
};

// Incremental, bounded HTTP/1.x response head parser.
//
// Pure: no sockets, no clock, no global state. The header block is bounded,
// duplicate Content-Length is rejected unless identical, obsolete line folding
// is rejected, and Transfer-Encoding conflicts are rejected.
class HttpResponseParser {
public:
    static constexpr std::size_t kMaxStatusLine = 8 * 1024;
    static constexpr std::size_t kMaxHeaderBlock = 64 * 1024;
    static constexpr std::size_t kMaxHeaders = 128;

    FeedResult feed(std::span<const std::byte> input, bool eof);

    [[nodiscard]] const HttpResponseHead& head() const noexcept { return head_; }
    [[nodiscard]] const BodyPlan& body_plan() const noexcept { return body_plan_; }
    [[nodiscard]] bool complete() const noexcept { return state_ == State::done; }
    // Bytes received after the head terminator, valid once complete.
    [[nodiscard]] std::span<const std::byte> remainder() const noexcept;

    void reset() noexcept;

private:
    enum class State { status_line, headers, done, failed };

    void parse_available() noexcept;
    bool parse_status_line(std::span<const std::byte> line) noexcept;
    bool parse_header_line(std::span<const std::byte> line) noexcept;
    bool finalize_head() noexcept;
    void fail() noexcept;

    State state_ = State::status_line;
    std::vector<std::byte> buffer_;
    std::size_t cursor_ = 0;
    HttpResponseHead head_;
    BodyPlan body_plan_;
};

} // namespace zeyqen::http
