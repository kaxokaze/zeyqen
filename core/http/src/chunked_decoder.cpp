#include <zeyqen/http/chunked_decoder.h>

#include <algorithm>
#include <charconv>
#include <cstring>

namespace zeyqen::http {
namespace {

char as_char(std::byte value) noexcept
{
    return static_cast<char>(value);
}

} // namespace

void ChunkedDecoder::reset() noexcept
{
    phase_ = Phase::size_line;
    remaining_ = 0;
    crlf_index_ = 0;
    line_.clear();
    trailer_bytes_ = 0;
    failed_ = false;
    complete_ = false;
}

void ChunkedDecoder::finish_size_line() noexcept
{
    std::string_view text = line_;
    const std::size_t semicolon = text.find(';');
    if (semicolon != std::string_view::npos) text = text.substr(0, semicolon);

    if (text.empty()) {
        failed_ = true;
        return;
    }

    std::uint64_t size = 0;
    const auto [pointer, error] =
        std::from_chars(text.data(), text.data() + text.size(), size, 16);
    if (error != std::errc{} || pointer != text.data() + text.size()) {
        failed_ = true;
        return;
    }

    if (size == 0) {
        phase_ = Phase::trailer;
        trailer_bytes_ = 0;
        return;
    }
    remaining_ = size;
    phase_ = Phase::data;
}

void ChunkedDecoder::finish_trailer_line() noexcept
{
    if (line_.empty()) {
        complete_ = true;
        return;
    }
    trailer_bytes_ += line_.size() + 2;
    if (trailer_bytes_ > kMaxTrailerBlock) failed_ = true;
}

ChunkedDecoder::Output ChunkedDecoder::feed(std::span<const std::byte> input,
                                            std::span<std::byte> out, bool eof)
{
    Output result;
    std::size_t in = 0;
    std::size_t produced = 0;

    while (in < input.size() && !failed_ && !complete_) {
        switch (phase_) {
        case Phase::size_line: {
            const char c = as_char(input[in]);
            ++in;
            if (c == '\n') {
                if (line_.empty() || line_.back() != '\r') {
                    failed_ = true;
                    break;
                }
                line_.pop_back();
                finish_size_line();
                line_.clear();
            } else {
                if (line_.size() >= kMaxLine) {
                    failed_ = true;
                    break;
                }
                line_.push_back(c);
            }
            break;
        }
        case Phase::data: {
            if (remaining_ == 0) {
                phase_ = Phase::data_crlf;
                crlf_index_ = 0;
                break;
            }
            if (produced == out.size()) {
                result.state = State::data;
                result.consumed = in;
                result.produced = produced;
                return result;
            }
            const std::size_t take = std::min<std::size_t>(
                {static_cast<std::size_t>(remaining_), out.size() - produced, input.size() - in});
            std::memcpy(out.data() + produced, input.data() + in, take);
            produced += take;
            in += take;
            remaining_ -= take;
            break;
        }
        case Phase::data_crlf: {
            const char c = as_char(input[in]);
            ++in;
            const char expected = crlf_index_ == 0 ? '\r' : '\n';
            if (c != expected) {
                failed_ = true;
                break;
            }
            ++crlf_index_;
            if (crlf_index_ == 2) {
                crlf_index_ = 0;
                phase_ = Phase::size_line;
            }
            break;
        }
        case Phase::trailer: {
            const char c = as_char(input[in]);
            ++in;
            if (c == '\n') {
                if (line_.empty() || line_.back() != '\r') {
                    failed_ = true;
                    break;
                }
                line_.pop_back();
                finish_trailer_line();
                line_.clear();
            } else {
                if (line_.size() + trailer_bytes_ >= kMaxTrailerBlock) {
                    failed_ = true;
                    break;
                }
                line_.push_back(c);
            }
            break;
        }
        }
    }

    result.consumed = in;
    result.produced = produced;
    if (failed_) {
        result.state = State::malformed;
    } else if (complete_) {
        result.state = State::complete;
    } else if (produced > 0) {
        result.state = State::data;
    } else if (eof) {
        result.state = State::malformed;
    } else {
        result.state = State::need_more;
    }
    return result;
}

} // namespace zeyqen::http
