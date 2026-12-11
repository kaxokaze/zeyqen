#include <zeyqen/platform/completion_port.h>

namespace zeyqen::platform {

std::optional<CompletionPort> CompletionPort::create(DWORD concurrency) noexcept
{
    HANDLE handle = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, concurrency);
    if (handle == nullptr) return std::nullopt;
    return CompletionPort(handle);
}

bool CompletionPort::associate(HANDLE handle, ULONG_PTR completion_key) noexcept
{
    return CreateIoCompletionPort(handle, handle_.get(), completion_key, 0) != nullptr;
}

bool CompletionPort::post(ULONG_PTR completion_key, DWORD bytes, OVERLAPPED* overlapped) noexcept
{
    return PostQueuedCompletionStatus(handle_.get(), bytes, completion_key, overlapped) != FALSE;
}

CompletionResult CompletionPort::wait(DWORD timeout_ms) noexcept
{
    CompletionResult result;
    OVERLAPPED* overlapped = nullptr;
    const BOOL ok = GetQueuedCompletionStatus(handle_.get(), &result.bytes, &result.key, &overlapped,
                                             timeout_ms);
    result.overlapped = overlapped;
    if (ok != FALSE) {
        result.dequeued = true;
        result.succeeded = true;
        return result;
    }
    // A failed I/O operation still dequeues a packet: lpOverlapped is non-null
    // and the error is the operation's error. Otherwise it was a timeout or a
    // port failure.
    result.error = GetLastError();
    result.dequeued = overlapped != nullptr;
    return result;
}

} // namespace zeyqen::platform
