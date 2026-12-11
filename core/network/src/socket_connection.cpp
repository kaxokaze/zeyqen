#include <zeyqen/network/socket_connection.h>

#include <mswsock.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace zeyqen::network {
namespace {

using ConnectExFn = BOOL(PASCAL*)(SOCKET, const sockaddr*, int, PVOID, DWORD, LPDWORD, LPOVERLAPPED);

ConnectExFn load_connect_ex(SOCKET socket) noexcept
{
    GUID guid = WSAID_CONNECTEX;
    ConnectExFn function = nullptr;
    DWORD bytes = 0;
    if (WSAIoctl(socket, SIO_GET_EXTENSION_FUNCTION_POINTER, &guid, sizeof(guid), &function,
                 sizeof(function), &bytes, nullptr, nullptr) == SOCKET_ERROR) {
        return nullptr;
    }
    return function;
}

DWORD bind_any(SOCKET socket, int address_family) noexcept
{
    if (address_family == AF_INET) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = 0;
        if (bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) ==
            SOCKET_ERROR) {
            return WSAGetLastError();
        }
        return ERROR_SUCCESS;
    }
    if (address_family == AF_INET6) {
        sockaddr_in6 address{};
        address.sin6_family = AF_INET6;
        address.sin6_addr = in6addr_any;
        address.sin6_port = 0;
        if (bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) ==
            SOCKET_ERROR) {
            return WSAGetLastError();
        }
        return ERROR_SUCCESS;
    }
    return WSAEAFNOSUPPORT;
}

ULONG clamp_length(std::size_t size) noexcept
{
    return static_cast<ULONG>(std::min<std::size_t>(size, (std::numeric_limits<ULONG>::max)()));
}

} // namespace

DWORD SocketConnection::open(int address_family) noexcept
{
    close();
    socket_.reset(
        WSASocketW(address_family, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED));
    if (!socket_.valid()) return WSAGetLastError();
    const DWORD error = bind_any(socket_.get(), address_family);
    if (error != ERROR_SUCCESS) socket_.reset();
    return error;
}

DWORD SocketConnection::connect(platform::CompletionPort& port, const Endpoint& endpoint) noexcept
{
    if (!socket_.valid()) return WSAENOTSOCK;
    if (pending_ != Operation::none) return WSAEINPROGRESS;

    key_ = reinterpret_cast<ULONG_PTR>(this);
    if (!port.associate(reinterpret_cast<HANDLE>(socket_.get()), key_)) return GetLastError();
    port_ = &port;

    const ConnectExFn connect_ex = load_connect_ex(socket_.get());
    if (connect_ex == nullptr) return WSAGetLastError();

    std::memset(&overlapped_, 0, sizeof(overlapped_));
    pending_ = Operation::connect;
    if (connect_ex(socket_.get(), reinterpret_cast<const sockaddr*>(&endpoint.address),
                   endpoint.length, nullptr, 0, nullptr, &overlapped_) == FALSE) {
        const DWORD error = WSAGetLastError();
        if (error != ERROR_IO_PENDING) {
            pending_ = Operation::none;
            return error;
        }
    }

    OperationResult result;
    const DWORD wait_error = wait(result);
    if (wait_error != ERROR_SUCCESS) return wait_error;
    return result.error;
}

DWORD SocketConnection::send_all(std::span<const std::byte> data) noexcept
{
    if (!socket_.valid()) return WSAENOTSOCK;

    std::size_t sent = 0;
    while (sent < data.size()) {
        if (pending_ != Operation::none) return WSAEINPROGRESS;
        const std::span<const std::byte> remaining = data.subspan(sent);
        WSABUF buffer{};
        buffer.len = clamp_length(remaining.size());
        buffer.buf = reinterpret_cast<char*>(const_cast<std::byte*>(remaining.data()));

        std::memset(&overlapped_, 0, sizeof(overlapped_));
        pending_ = Operation::send;
        if (WSASend(socket_.get(), &buffer, 1, nullptr, 0, &overlapped_, nullptr) == SOCKET_ERROR) {
            const DWORD error = WSAGetLastError();
            if (error != ERROR_IO_PENDING) {
                pending_ = Operation::none;
                return error;
            }
        }

        OperationResult result;
        const DWORD wait_error = wait(result);
        if (wait_error != ERROR_SUCCESS) return wait_error;
        if (result.error != ERROR_SUCCESS) return result.error;
        if (result.bytes == 0) return WSAECONNRESET;
        sent += result.bytes;
    }
    return ERROR_SUCCESS;
}

DWORD SocketConnection::receive_some(std::span<std::byte> buffer, DWORD& received) noexcept
{
    const DWORD submit_error = submit_receive(buffer);
    if (submit_error != ERROR_SUCCESS) return submit_error;

    OperationResult result;
    const DWORD wait_error = wait(result);
    if (wait_error != ERROR_SUCCESS) return wait_error;
    received = result.bytes;
    return result.error;
}

DWORD SocketConnection::submit_receive(std::span<std::byte> buffer) noexcept
{
    if (!socket_.valid() || port_ == nullptr) return WSAENOTSOCK;
    if (pending_ != Operation::none) return WSAEINPROGRESS;

    WSABUF wsabuf{};
    wsabuf.len = clamp_length(buffer.size());
    wsabuf.buf = reinterpret_cast<char*>(buffer.data());
    DWORD flags = 0;

    std::memset(&overlapped_, 0, sizeof(overlapped_));
    pending_ = Operation::receive;
    if (WSARecv(socket_.get(), &wsabuf, 1, nullptr, &flags, &overlapped_, nullptr) == SOCKET_ERROR) {
        const DWORD error = WSAGetLastError();
        if (error != ERROR_IO_PENDING) {
            pending_ = Operation::none;
            return error;
        }
    }
    return ERROR_SUCCESS;
}

DWORD SocketConnection::wait(OperationResult& result) noexcept
{
    if (port_ == nullptr || pending_ == Operation::none) return ERROR_INVALID_OPERATION;

    for (;;) {
        const platform::CompletionResult completion = port_->wait();
        if (!completion.dequeued) {
            result.error = completion.error;
            return completion.error != ERROR_SUCCESS ? completion.error : ERROR_INVALID_HANDLE;
        }
        if (completion.overlapped != &overlapped_ || completion.key != key_) continue;
        pending_ = Operation::none;
        result.bytes = completion.bytes;
        result.error = completion.succeeded ? ERROR_SUCCESS : completion.error;
        return ERROR_SUCCESS;
    }
}

DWORD SocketConnection::cancel_pending() noexcept
{
    if (pending_ == Operation::none) return ERROR_NOT_FOUND;
    if (CancelIoEx(reinterpret_cast<HANDLE>(socket_.get()), &overlapped_) == FALSE) {
        const DWORD error = GetLastError();
        // Already completed: its packet is queued and wait() will consume it.
        if (error != ERROR_NOT_FOUND) return error;
    }
    return ERROR_SUCCESS;
}

void SocketConnection::close() noexcept
{
    if (socket_.valid()) {
        if (pending_ != Operation::none) {
            // The overlapped structure belongs to this object, so the aborted
            // completion must be drained before the socket is closed.
            CancelIoEx(reinterpret_cast<HANDLE>(socket_.get()), &overlapped_);
            OperationResult ignored;
            (void)wait(ignored);
        }
        socket_.reset();
    }
    port_ = nullptr;
    pending_ = Operation::none;
}

} // namespace zeyqen::network
