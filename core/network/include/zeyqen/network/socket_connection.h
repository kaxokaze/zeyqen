#pragma once

#include <winsock2.h>
#include <windows.h>

#include <cstddef>
#include <span>

#include <zeyqen/network/endpoint.h>
#include <zeyqen/network/unique_socket.h>
#include <zeyqen/platform/completion_port.h>

namespace zeyqen::network {

// Outcome of one completed overlapped operation.
struct OperationResult {
    DWORD error = ERROR_SUCCESS;
    DWORD bytes = 0;
};

// One TCP connection performing overlapped I/O through an IOCP.
//
// Single-owner model: one pending operation at a time. Buffers passed to
// submit_receive (and to send/receive helpers) must remain valid until the
// operation completes.
class SocketConnection {
public:
    SocketConnection() noexcept = default;
    ~SocketConnection() { close(); }

    SocketConnection(const SocketConnection&) = delete;
    SocketConnection& operator=(const SocketConnection&) = delete;

    // Creates an overlapped TCP socket of the given family and binds it to any
    // address, which ConnectEx requires.
    [[nodiscard]] DWORD open(int address_family) noexcept;

    // Associates the socket with the port and connects using ConnectEx.
    [[nodiscard]] DWORD connect(zeyqen::platform::CompletionPort& port,
                                const Endpoint& endpoint) noexcept;

    // Sends all bytes, waiting for each overlapped send.
    [[nodiscard]] DWORD send_all(std::span<const std::byte> data) noexcept;

    // Receives once, waiting for completion.
    [[nodiscard]] DWORD receive_some(std::span<std::byte> buffer, DWORD& received) noexcept;

    // Submits an overlapped receive without waiting.
    [[nodiscard]] DWORD submit_receive(std::span<std::byte> buffer) noexcept;

    // Waits for the pending operation. Returns the wait's own status;
    // the I/O status is in result.error.
    [[nodiscard]] DWORD wait(OperationResult& result) noexcept;

    // Cancels the pending operation, if any. Its aborted completion is left
    // for wait() to consume.
    [[nodiscard]] DWORD cancel_pending() noexcept;

    // Cancels and drains any pending operation, then closes the socket.
    void close() noexcept;

    [[nodiscard]] SOCKET socket() const noexcept { return socket_.get(); }
    [[nodiscard]] bool has_pending_operation() const noexcept { return pending_ != Operation::none; }

private:
    enum class Operation { none, connect, send, receive };

    UniqueSocket socket_;
    zeyqen::platform::CompletionPort* port_ = nullptr;
    OVERLAPPED overlapped_{};
    Operation pending_ = Operation::none;
    ULONG_PTR key_ = 0;
};

} // namespace zeyqen::network
