#pragma once

#include <winsock2.h>

#include <cstdint>
#include <string>

namespace zeyqen::network {

// One resolved socket address (IPv4 or IPv6).
struct Endpoint {
    sockaddr_storage address{};
    int length = 0;
};

[[nodiscard]] int family(const Endpoint& endpoint) noexcept;
[[nodiscard]] std::uint16_t port(const Endpoint& endpoint) noexcept;
[[nodiscard]] std::string to_string(const Endpoint& endpoint);

} // namespace zeyqen::network
