#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace zeyqen::http {

// Incremental chunked transfer decoder.
//
// Streams decoded bytes into a caller-provided buffer; never allocates per
// chunk. Chunk-size lines and the trailer block are bounded.
class ChunkedDecoder {
public:
    static constexpr std::size_t kMaxLine = 1024;
    static constexpr std::size_t kMaxTrailerBlock = 64 * 1024;

    enum class State {
        need_more,
        data,
        complete,
        malformed,
    };

    struct Output {
        State state = State::need_more;
        std::size_t consumed = 0;
        std::size_t produced = 0;
    };

    // Decodes as much as fits. Call again with the unconsumed input when the
    // output buffer filled up. `eof` marks the end of the underlying stream.
    Output feed(std::span<const std::byte> input, std::span<std::byte> out, bool eof);

    void reset() noexcept;

private:
    enum class Phase { size_line, data, data_crlf, trailer };

    bool append_line_byte(std::byte byte) noexcept;
    void finish_size_line() noexcept;
    void finish_trailer_line() noexcept;

    Phase phase_ = Phase::size_line;
    std::uint64_t remaining_ = 0;
    std::size_t crlf_index_ = 0;
    std::string line_;
    std::size_t trailer_bytes_ = 0;
    bool failed_ = false;
    bool complete_ = false;
};

} // namespace zeyqen::http
