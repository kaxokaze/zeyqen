// M7: Native Messaging framing and caller validation.

#include <winsock2.h>
#include <windows.h>

#include <cstring>
#include <string>
#include <vector>

#include "caller_validation.h"
#include "native_messaging.h"

#include "test_harness.h"

namespace {

std::vector<std::byte> text(std::string_view value)
{
    std::vector<std::byte> out(value.size());
    std::memcpy(out.data(), value.data(), value.size());
    return out;
}

void test_framing()
{
    HANDLE read_end = nullptr;
    HANDLE write_end = nullptr;
    CHECK(CreatePipe(&read_end, &write_end, nullptr, 0) != FALSE);

    const std::vector<std::byte> payload = text("{\"v\":1,\"type\":\"submit\"}");
    CHECK(zeyqen::host::write_message(write_end, payload) == ERROR_SUCCESS);

    std::vector<std::byte> received;
    CHECK(zeyqen::host::read_message(read_end, received) == ERROR_SUCCESS);
    CHECK(received == payload);

    // Oversized frame is rejected from its prefix alone.
    const std::uint32_t huge = 8 * 1024 * 1024;
    std::byte prefix[4] = {
        static_cast<std::byte>(huge & 0xff),
        static_cast<std::byte>((huge >> 8) & 0xff),
        static_cast<std::byte>((huge >> 16) & 0xff),
        static_cast<std::byte>((huge >> 24) & 0xff),
    };
    DWORD written = 0;
    WriteFile(write_end, prefix, 4, &written, nullptr);
    CHECK(zeyqen::host::read_message(read_end, received) == ERROR_BUFFER_OVERFLOW);

    // Oversized outbound message is rejected.
    std::vector<std::byte> too_big(zeyqen::host::kMaxHostMessage + 1);
    CHECK(zeyqen::host::write_message(write_end, too_big) == ERROR_BUFFER_OVERFLOW);

    CloseHandle(write_end);
    // Clean end of stream.
    CHECK(zeyqen::host::read_message(read_end, received) == ERROR_HANDLE_EOF);
    CloseHandle(read_end);
}

void test_origin_validation()
{
    const std::vector<std::string> allowed = {"abcdefghijklmnopabcdefghijklmnop"};

    CHECK(zeyqen::host::is_allowed_origin(
        "chrome-extension://abcdefghijklmnopabcdefghijklmnop/", allowed));
    CHECK(!zeyqen::host::is_allowed_origin(
        "chrome-extension://ponmlkjihgfedcbaponmlkjihgfedcba/", allowed));
    CHECK(!zeyqen::host::is_allowed_origin("chrome-extension://short/", allowed));
    CHECK(!zeyqen::host::is_allowed_origin("https://example.com/", allowed));
    CHECK(!zeyqen::host::is_allowed_origin("", allowed));
    // Fail closed with no allowlist.
    CHECK(!zeyqen::host::is_allowed_origin(
        "chrome-extension://abcdefghijklmnopabcdefghijklmnop/", {}));

    CHECK(zeyqen::host::extension_id_from_origin(
              "chrome-extension://abcdefghijklmnopabcdefghijklmnop/") ==
          "abcdefghijklmnopabcdefghijklmnop");
    CHECK(zeyqen::host::extension_id_from_origin("chrome-extension://zz/").empty());
}

} // namespace

int main()
{
    test_framing();
    test_origin_validation();
    return zeyqen::test::failures == 0 ? 0 : 1;
}
