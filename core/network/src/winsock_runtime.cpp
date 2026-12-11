#include <zeyqen/network/winsock_runtime.h>

#include <winsock2.h>

namespace zeyqen::network {

WinsockRuntime::WinsockRuntime() noexcept
{
    WSADATA data{};
    error_ = WSAStartup(MAKEWORD(2, 2), &data);
    started_ = error_ == 0;
}

WinsockRuntime::~WinsockRuntime()
{
    if (started_) WSACleanup();
}

} // namespace zeyqen::network
