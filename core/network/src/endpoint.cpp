#include <zeyqen/network/endpoint.h>

#include <ws2tcpip.h>

namespace zeyqen::network {

int family(const Endpoint& endpoint) noexcept
{
    return static_cast<int>(endpoint.address.ss_family);
}

std::uint16_t port(const Endpoint& endpoint) noexcept
{
    if (endpoint.address.ss_family == AF_INET) {
        const auto* address = reinterpret_cast<const sockaddr_in*>(&endpoint.address);
        return ntohs(address->sin_port);
    }
    if (endpoint.address.ss_family == AF_INET6) {
        const auto* address = reinterpret_cast<const sockaddr_in6*>(&endpoint.address);
        return ntohs(address->sin6_port);
    }
    return 0;
}

std::string to_string(const Endpoint& endpoint)
{
    char host[NI_MAXHOST] = {};
    char service[NI_MAXSERV] = {};
    const int result =
        getnameinfo(reinterpret_cast<const sockaddr*>(&endpoint.address), endpoint.length, host,
                    NI_MAXHOST, service, NI_MAXSERV, NI_NUMERICHOST | NI_NUMERICSERV);
    if (result != 0) return "<invalid endpoint>";
    return std::string(host) + ":" + service;
}

} // namespace zeyqen::network
