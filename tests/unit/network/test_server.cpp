#include "test_server.h"

#include <ws2tcpip.h>

namespace zeyqen::test {

EchoServer::EchoServer()
{
    listener_.reset(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!listener_.valid()) return;

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;

    if (bind(listener_.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) ==
        SOCKET_ERROR) {
        listener_.reset();
        return;
    }
    if (listen(listener_.get(), SOMAXCONN) == SOCKET_ERROR) {
        listener_.reset();
        return;
    }

    int length = sizeof(address);
    if (getsockname(listener_.get(), reinterpret_cast<sockaddr*>(&address), &length) ==
        SOCKET_ERROR) {
        listener_.reset();
        return;
    }

    port_ = ntohs(address.sin_port);
    thread_ = std::thread([this] { run(); });
}

EchoServer::~EchoServer()
{
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

void EchoServer::run()
{
    while (!stop_) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(listener_.get(), &set);
        timeval timeout{};
        timeout.tv_usec = 100000;

        const int ready = select(0, &set, nullptr, nullptr, &timeout);
        if (ready <= 0) continue;

        const SOCKET client = accept(listener_.get(), nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;

        char buffer[4] = {};
        const int received = recv(client, buffer, 4, MSG_WAITALL);
        if (received == 4) send(client, buffer, 4, 0);
        closesocket(client);
    }
}

} // namespace zeyqen::test
