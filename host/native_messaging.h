#pragma once

#include <windows.h>

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace zeyqen::host {

// Upper bounds for one Native Messaging frame.
inline constexpr std::size_t kMaxHostMessage = 1 * 1024 * 1024;  // host -> browser
inline constexpr std::size_t kMaxBrowserMessage = 4 * 1024 * 1024; // browser -> host

// Reads one length-prefixed message (4-byte little-endian length).
// Returns ERROR_SUCCESS, ERROR_HANDLE_EOF on clean end of stream, or another
// Win32 error. Oversized frames are rejected with ERROR_MESSAGE_TOO_LONG.
[[nodiscard]] DWORD read_message(HANDLE input, std::vector<std::byte>& message,
                                std::size_t max_size = kMaxBrowserMessage) noexcept;

// Writes one length-prefixed message. Returns ERROR_SUCCESS or a Win32 error.
[[nodiscard]] DWORD write_message(HANDLE output, std::span<const std::byte> message,
                                 std::size_t max_size = kMaxHostMessage) noexcept;

// Convenience for text payloads.
[[nodiscard]] DWORD write_text(HANDLE output, std::string_view text) noexcept;

} // namespace zeyqen::host
