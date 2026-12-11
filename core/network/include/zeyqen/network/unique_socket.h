#pragma once

#include <winsock2.h>

#include <utility>

namespace zeyqen::network {

// Owns a SOCKET and closes it exactly once.
class UniqueSocket {
public:
    UniqueSocket() noexcept = default;
    explicit UniqueSocket(SOCKET socket) noexcept : socket_(socket) {}

    ~UniqueSocket() { reset(); }

    UniqueSocket(const UniqueSocket&) = delete;
    UniqueSocket& operator=(const UniqueSocket&) = delete;

    UniqueSocket(UniqueSocket&& other) noexcept : socket_(std::exchange(other.socket_, INVALID_SOCKET))
    {
    }

    UniqueSocket& operator=(UniqueSocket&& other) noexcept
    {
        if (this != &other) reset(std::exchange(other.socket_, INVALID_SOCKET));
        return *this;
    }

    [[nodiscard]] SOCKET get() const noexcept { return socket_; }
    [[nodiscard]] bool valid() const noexcept { return socket_ != INVALID_SOCKET; }

    void reset(SOCKET socket = INVALID_SOCKET) noexcept
    {
        if (valid()) closesocket(socket_);
        socket_ = socket;
    }

    [[nodiscard]] SOCKET release() noexcept { return std::exchange(socket_, INVALID_SOCKET); }

private:
    SOCKET socket_ = INVALID_SOCKET;
};

} // namespace zeyqen::network
