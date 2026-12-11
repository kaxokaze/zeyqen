#include "native_messaging.h"

#include <cstring>

namespace zeyqen::host {
namespace {

bool read_exact(HANDLE input, std::byte* data, DWORD size) noexcept
{
    DWORD offset = 0;
    while (offset < size) {
        DWORD read = 0;
        if (!ReadFile(input, data + offset, size - offset, &read, nullptr)) {
            return GetLastError() == ERROR_BROKEN_PIPE ? false : false;
        }
        if (read == 0) return false;
        offset += read;
    }
    return true;
}

bool write_exact(HANDLE output, const std::byte* data, DWORD size) noexcept
{
    DWORD offset = 0;
    while (offset < size) {
        DWORD written = 0;
        if (!WriteFile(output, data + offset, size - offset, &written, nullptr)) return false;
        offset += written;
    }
    return true;
}

} // namespace

DWORD read_message(HANDLE input, std::vector<std::byte>& message, std::size_t max_size) noexcept
{
    message.clear();
    std::byte prefix[4] = {};
    DWORD read = 0;
    if (!ReadFile(input, prefix, 4, &read, nullptr)) {
        const DWORD error = GetLastError();
        return (error == ERROR_BROKEN_PIPE || error == ERROR_HANDLE_EOF) ? ERROR_HANDLE_EOF : error;
    }
    if (read == 0) return ERROR_HANDLE_EOF;
    if (read != 4) {
        if (!read_exact(input, prefix + read, 4 - read)) return ERROR_HANDLE_EOF;
    }

    const std::uint32_t length = static_cast<std::uint32_t>(prefix[0]) |
                                 (static_cast<std::uint32_t>(prefix[1]) << 8) |
                                 (static_cast<std::uint32_t>(prefix[2]) << 16) |
                                 (static_cast<std::uint32_t>(prefix[3]) << 24);
    if (length > max_size) return ERROR_BUFFER_OVERFLOW;

    message.resize(length);
    if (length > 0 && !read_exact(input, message.data(), length)) return ERROR_HANDLE_EOF;
    return ERROR_SUCCESS;
}

DWORD write_message(HANDLE output, std::span<const std::byte> message, std::size_t max_size) noexcept
{
    if (message.size() > max_size) return ERROR_BUFFER_OVERFLOW;
    const auto length = static_cast<std::uint32_t>(message.size());
    std::byte prefix[4] = {
        static_cast<std::byte>(length & 0xff),
        static_cast<std::byte>((length >> 8) & 0xff),
        static_cast<std::byte>((length >> 16) & 0xff),
        static_cast<std::byte>((length >> 24) & 0xff),
    };
    if (!write_exact(output, prefix, 4)) return GetLastError();
    if (length > 0 && !write_exact(output, message.data(), length)) return GetLastError();
    return ERROR_SUCCESS;
}

DWORD write_text(HANDLE output, std::string_view text) noexcept
{
    return write_message(
        output, std::span<const std::byte>(reinterpret_cast<const std::byte*>(text.data()),
                                          text.size()));
}

} // namespace zeyqen::host
