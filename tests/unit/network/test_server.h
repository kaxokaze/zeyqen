#pragma once

#include <winsock2.h>

#include <atomic>
#include <cstdint>
#include <thread>

#include <zeyqen/network/unique_socket.h>

namespace zeyqen::test {

// Blocking IPv4 echo server on loopback: accepts one connection at a time,
// reads exactly four bytes and echoes them back. Used by the IOCP socket test.
class EchoServer {
public:
    EchoServer();
    ~EchoServer();

    EchoServer(const EchoServer&) = delete;
    EchoServer& operator=(const EchoServer&) = delete;

    // Zero when setup failed.
    [[nodiscard]] std::uint16_t port() const noexcept { return port_; }

private:
    void run();

    zeyqen::network::UniqueSocket listener_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::uint16_t port_ = 0;
};

} // namespace zeyqen::test
