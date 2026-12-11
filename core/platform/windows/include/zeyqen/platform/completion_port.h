#pragma once

#include <windows.h>

#include <optional>

#include <zeyqen/platform/unique_handle.h>

namespace zeyqen::platform {

// Result of one GetQueuedCompletionStatus wait.
struct CompletionResult {
    DWORD bytes = 0;
    ULONG_PTR key = 0;
    OVERLAPPED* overlapped = nullptr;
    DWORD error = ERROR_SUCCESS;
    // A completion packet was dequeued (successful or failed I/O).
    bool dequeued = false;
    // The dequeued packet indicates successful I/O.
    bool succeeded = false;
};

// RAII wrapper around a Windows I/O completion port.
class CompletionPort {
public:
    CompletionPort() = delete;

    // Creates a completion port with the given concurrency limit (0 = default).
    [[nodiscard]] static std::optional<CompletionPort> create(DWORD concurrency = 0) noexcept;

    CompletionPort(const CompletionPort&) = delete;
    CompletionPort& operator=(const CompletionPort&) = delete;
    CompletionPort(CompletionPort&&) noexcept = default;
    CompletionPort& operator=(CompletionPort&&) noexcept = default;

    // Associates a handle (socket, file) with this port.
    [[nodiscard]] bool associate(HANDLE handle, ULONG_PTR completion_key) noexcept;

    // Queues a custom packet on the port.
    [[nodiscard]] bool post(ULONG_PTR completion_key, DWORD bytes, OVERLAPPED* overlapped) noexcept;

    // Waits for one packet. On timeout or port failure no packet is dequeued.
    [[nodiscard]] CompletionResult wait(DWORD timeout_ms = INFINITE) noexcept;

    [[nodiscard]] HANDLE handle() const noexcept { return handle_.get(); }

private:
    explicit CompletionPort(HANDLE handle) noexcept : handle_(handle) {}

    UniqueHandle handle_;
};

} // namespace zeyqen::platform
