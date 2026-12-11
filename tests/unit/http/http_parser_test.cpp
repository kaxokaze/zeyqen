// HTTP head parser, Content-Range parser and chunked decoder tests,
// including incremental equivalence and a seeded property loop.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <zeyqen/http/chunked_decoder.h>
#include <zeyqen/http/content_range.h>
#include <zeyqen/http/parser.h>
#include <zeyqen/http/url.h>

#include "test_harness.h"

namespace {

using zeyqen::http::BodyFraming;
using zeyqen::http::BodyPlan;
using zeyqen::http::ChunkedDecoder;
using zeyqen::http::HttpResponseHead;
using zeyqen::http::HttpResponseParser;
using zeyqen::http::ParseState;

std::vector<std::byte> bytes(std::string_view text)
{
    std::vector<std::byte> out(text.size());
    std::memcpy(out.data(), text.data(), text.size());
    return out;
}

struct ParseOutcome {
    ParseState state = ParseState::need_more;
    HttpResponseHead head;
    BodyPlan plan;
    std::string remainder;
};

ParseOutcome parse_all(std::string_view text, bool eof = true)
{
    HttpResponseParser parser;
    const std::vector<std::byte> input = bytes(text);
    const auto result = parser.feed(input, eof);
    ParseOutcome outcome;
    outcome.state = result.state;
    outcome.head = parser.head();
    outcome.plan = parser.body_plan();
    const auto remainder = parser.remainder();
    outcome.remainder.assign(reinterpret_cast<const char*>(remainder.data()), remainder.size());
    return outcome;
}

ParseOutcome parse_incremental(std::string_view text, std::size_t step, bool eof = true)
{
    HttpResponseParser parser;
    const std::vector<std::byte> input = bytes(text);
    std::size_t offset = 0;
    ParseState state = ParseState::need_more;
    while (offset < input.size() && state == ParseState::need_more) {
        const std::size_t take = std::min(step, input.size() - offset);
        const auto result = parser.feed(
            std::span<const std::byte>(input.data() + offset, take), eof && offset + take == input.size());
        offset += result.consumed;
        state = result.state;
        if (result.consumed == 0 && state == ParseState::need_more && take == 0) break;
    }
    ParseOutcome outcome;
    outcome.state = state;
    outcome.head = parser.head();
    outcome.plan = parser.body_plan();
    return outcome;
}

struct ChunkOutcome {
    ChunkedDecoder::State state = ChunkedDecoder::State::need_more;
    std::string decoded;
};

ChunkOutcome decode_chunked(std::string_view text, bool eof = true, std::size_t out_capacity = 65536)
{
    ChunkedDecoder decoder;
    std::vector<std::byte> out(out_capacity);
    const std::vector<std::byte> input = bytes(text);
    std::span<const std::byte> rest = input;
    ChunkOutcome outcome;
    for (;;) {
        const auto result = decoder.feed(rest, std::span<std::byte>(out), eof);
        outcome.decoded.append(reinterpret_cast<const char*>(out.data()), result.produced);
        rest = rest.subspan(result.consumed);
        outcome.state = result.state;
        if (result.state == ChunkedDecoder::State::complete ||
            result.state == ChunkedDecoder::State::malformed) {
            break;
        }
        if (rest.empty() && result.produced == 0) break;
    }
    return outcome;
}

void test_parser_valid()
{
    const ParseOutcome basic = parse_all("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n");
    CHECK(basic.state == ParseState::complete);
    CHECK(basic.head.status == 200);
    CHECK(basic.head.reason == "OK");
    CHECK(basic.plan.framing == BodyFraming::content_length);
    CHECK(basic.plan.content_length == 10);

    const ParseOutcome ranged =
        parse_all("HTTP/1.1 206 Partial Content\r\nContent-Range: bytes 0-99/1000\r\n"
                  "Content-Length: 100\r\n\r\n");
    CHECK(ranged.state == ParseState::complete);
    CHECK(ranged.head.status == 206);
    CHECK(ranged.head.find("content-range") != nullptr);

    const ParseOutcome chunked =
        parse_all("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n");
    CHECK(chunked.state == ParseState::complete);
    CHECK(chunked.plan.framing == BodyFraming::chunked);

    const ParseOutcome until_close = parse_all("HTTP/1.1 200 OK\r\n\r\n");
    CHECK(until_close.state == ParseState::complete);
    CHECK(until_close.plan.framing == BodyFraming::none);

    const ParseOutcome no_content = parse_all("HTTP/1.1 204 No Content\r\n\r\n");
    CHECK(no_content.state == ParseState::complete);
    CHECK(no_content.plan.framing == BodyFraming::none);

    const ParseOutcome duplicate_same =
        parse_all("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nContent-Length: 5\r\n\r\n");
    CHECK(duplicate_same.state == ParseState::complete);
    CHECK(duplicate_same.plan.content_length == 5);

    const ParseOutcome remainder =
        parse_all("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nBODY");
    CHECK(remainder.state == ParseState::complete);
    CHECK(remainder.remainder == "BODY");
}

void test_parser_rejects()
{
    CHECK(parse_all("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\n").state ==
          ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nTransfer-Encoding: chunked\r\n\r\n")
              .state == ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n\r\n").state ==
          ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\r\nX-Test: one\r\n two\r\n\r\n").state ==
          ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\r\nBad Name: value\r\n\r\n").state == ParseState::malformed);
    CHECK(parse_all("HTTP/2.0 200 OK\r\n\r\n").state == ParseState::malformed);
    CHECK(parse_all("garbage\r\n\r\n").state == ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\nContent-Length: 5\n\n").state == ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\r\nContent-Length: -5\r\n\r\n").state ==
          ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\r\nContent-Length: 5").state == ParseState::malformed);
    CHECK(parse_all("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\n", false).state ==
          ParseState::complete);

    std::string many_headers = "HTTP/1.1 200 OK\r\n";
    for (int i = 0; i < 200; ++i) many_headers += "X-H" + std::to_string(i) + ": v\r\n";
    many_headers += "\r\n";
    CHECK(parse_all(many_headers, false).state == ParseState::malformed);

    std::string long_header = "HTTP/1.1 200 OK\r\nX-Long: ";
    long_header.append(70 * 1024, 'a');
    CHECK(parse_all(long_header, false).state == ParseState::malformed);
}

void test_parser_incremental()
{
    const std::string_view message =
        "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes 0-1023/4096\r\n"
        "ETag: \"abc\"\r\nContent-Length: 1024\r\n\r\n";
    for (const std::size_t step : {1u, 2u, 3u, 7u, 64u}) {
        const ParseOutcome outcome = parse_incremental(message, step);
        CHECK(outcome.state == ParseState::complete);
        CHECK(outcome.head.status == 206);
        CHECK(outcome.plan.content_length == 1024);
    }
}

void test_content_range()
{
    const auto valid = zeyqen::http::parse_content_range("bytes 0-99/1000");
    CHECK(valid.has_value());
    CHECK(valid->first == 0 && valid->last == 99 && valid->total == 1000 && valid->total_known);

    const auto unknown_total = zeyqen::http::parse_content_range("bytes 10-19/*");
    CHECK(unknown_total.has_value());
    CHECK(!unknown_total->total_known);

    const auto unsatisfied = zeyqen::http::parse_content_range("bytes */1000");
    CHECK(unsatisfied.has_value());
    CHECK(unsatisfied->unsatisfied && unsatisfied->total == 1000);

    CHECK(!zeyqen::http::parse_content_range("bytes 100-99/1000").has_value());
    CHECK(!zeyqen::http::parse_content_range("bytes 0-1000/1000").has_value());
    CHECK(!zeyqen::http::parse_content_range("bytes 0-99").has_value());
    CHECK(!zeyqen::http::parse_content_range("items 0-99/1000").has_value());
    CHECK(!zeyqen::http::parse_content_range("bytes 0-99/").has_value());
    CHECK(!zeyqen::http::parse_content_range("bytes 0-99/18446744073709551616").has_value());
    CHECK(!zeyqen::http::parse_content_range("bytes -1-99/1000").has_value());
}

void test_url()
{
    const auto basic = zeyqen::http::parse_url("http://Example.COM:8080/a/b?q=1#frag");
    CHECK(basic.has_value());
    if (basic) {
        CHECK(basic->scheme == "http");
        CHECK(basic->host == "example.com");
        CHECK(basic->port == 8080);
        CHECK(basic->target == "/a/b?q=1");
        CHECK(basic->authority() == "example.com:8080");
    }

    const auto secure = zeyqen::http::parse_url("https://example.com");
    CHECK(secure.has_value());
    if (secure) {
        CHECK(secure->port == 443);
        CHECK(secure->target == "/");
        CHECK(secure->secure());
    }

    const auto ipv6 = zeyqen::http::parse_url("http://[::1]:8080/x");
    CHECK(ipv6.has_value());
    if (ipv6) {
        CHECK(ipv6->host == "::1");
        CHECK(ipv6->authority() == "[::1]:8080");
    }

    CHECK(!zeyqen::http::parse_url("ftp://example.com/").has_value());
    CHECK(!zeyqen::http::parse_url("http://user:pass@example.com/").has_value());
    CHECK(!zeyqen::http::parse_url("http://example.com:0/").has_value());
    CHECK(!zeyqen::http::parse_url("http://example.com:99999/").has_value());
    CHECK(!zeyqen::http::parse_url("http://exa mple.com/").has_value());
    CHECK(!zeyqen::http::parse_url("/relative").has_value());
}

void test_chunked()
{
    const ChunkOutcome simple = decode_chunked("5\r\nhello\r\n0\r\n\r\n");
    CHECK(simple.state == ChunkedDecoder::State::complete);
    CHECK(simple.decoded == "hello");

    const ChunkOutcome multiple = decode_chunked("4\r\nping\r\n4\r\npong\r\n0\r\n\r\n");
    CHECK(multiple.state == ChunkedDecoder::State::complete);
    CHECK(multiple.decoded == "pingpong");

    const ChunkOutcome extension = decode_chunked("5;name=value\r\nhello\r\n0\r\n\r\n");
    CHECK(extension.state == ChunkedDecoder::State::complete);
    CHECK(extension.decoded == "hello");

    const ChunkOutcome trailers = decode_chunked("3\r\nabc\r\n0\r\nX-Trail: 1\r\n\r\n");
    CHECK(trailers.state == ChunkedDecoder::State::complete);
    CHECK(trailers.decoded == "abc");

    const ChunkOutcome bad_size = decode_chunked("zz\r\n");
    CHECK(bad_size.state == ChunkedDecoder::State::malformed);

    const ChunkOutcome truncated = decode_chunked("5\r\nhel");
    CHECK(truncated.state == ChunkedDecoder::State::malformed);

    const ChunkOutcome small_output = decode_chunked("5\r\nhello\r\n0\r\n\r\n", true, 2);
    CHECK(small_output.state == ChunkedDecoder::State::complete);
    CHECK(small_output.decoded == "hello");
}

std::uint32_t g_random = 0x12345678u;

std::uint32_t next_random()
{
    g_random = (g_random ^ (g_random << 13)) & 0xffffffffu;
    g_random = (g_random ^ (g_random >> 17)) & 0xffffffffu;
    g_random = (g_random ^ (g_random << 5)) & 0xffffffffu;
    return g_random;
}

void test_properties()
{
    // Random bytes must never crash the parser or the decoder, and every
    // reported count must stay inside its buffers.
    for (int iteration = 0; iteration < 5000; ++iteration) {
        const std::size_t length = next_random() % 1024;
        std::vector<std::byte> input(length);
        for (std::byte& value : input) value = static_cast<std::byte>(next_random() & 0xff);

        HttpResponseParser parser;
        const auto result = parser.feed(input, (next_random() & 1) == 0);
        CHECK(result.consumed <= input.size());
        CHECK(result.state == ParseState::need_more || result.state == ParseState::complete ||
              result.state == ParseState::malformed);
        CHECK(parser.remainder().size() <= input.size());

        ChunkedDecoder decoder;
        std::vector<std::byte> out(64);
        const auto chunk_result = decoder.feed(input, out, (next_random() & 1) == 0);
        CHECK(chunk_result.consumed <= input.size());
        CHECK(chunk_result.produced <= out.size());
    }
}

} // namespace

int main()
{
    test_parser_valid();
    test_parser_rejects();
    test_parser_incremental();
    test_content_range();
    test_url();
    test_chunked();
    test_properties();
    return zeyqen::test::failures == 0 ? 0 : 1;
}
