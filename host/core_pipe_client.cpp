#include "core_pipe_client.h"

#include "native_messaging.h"

namespace zeyqen::host {

DWORD submit_to_core(std::span<const std::byte> request, std::vector<std::byte>& response,
                     DWORD timeout_ms) noexcept
{
    response.clear();
    if (!WaitNamedPipeW(kCorePipeName, timeout_ms)) {
        const DWORD error = GetLastError();
        return error == ERROR_SEM_TIMEOUT ? ERROR_PIPE_NOT_CONNECTED : error;
    }

    HANDLE pipe = CreateFileW(kCorePipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return GetLastError();

    DWORD error = write_message(pipe, request);
    if (error == ERROR_SUCCESS) {
        error = read_message(pipe, response);
    }
    CloseHandle(pipe);
    return error;
}

} // namespace zeyqen::host
