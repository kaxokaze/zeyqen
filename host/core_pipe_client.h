#pragma once

#include <windows.h>

#include <cstddef>
#include <span>
#include <vector>

namespace zeyqen::host {

// Name of the core's local IPC pipe. The core owns the server end.
inline constexpr const wchar_t* kCorePipeName = L"\\\\.\\pipe\\zeyqen-core";

// Sends one framed request to the core and receives one framed response.
// Returns ERROR_SUCCESS, ERROR_PIPE_NOT_CONNECTED when the core is absent, or
// another Win32 error.
[[nodiscard]] DWORD submit_to_core(std::span<const std::byte> request,
                                  std::vector<std::byte>& response,
                                  DWORD timeout_ms = 500) noexcept;

} // namespace zeyqen::host
