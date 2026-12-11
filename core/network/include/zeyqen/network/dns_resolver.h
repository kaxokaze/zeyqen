#pragma once

#include <windows.h>

#include <string_view>
#include <vector>

#include <zeyqen/network/endpoint.h>

namespace zeyqen::network {

// Resolves host/service through GetAddrInfoExW.
//
// The request is issued as an overlapped operation. Until the serial control
// executor exists (M4/M5), this call waits for the request's completion event
// on the calling thread; the wait is bounded and the request is cancelled on
// timeout. The result is a list of stream endpoints for IPv4 and IPv6.
class DnsResolver {
public:
    // Returns 0 on success, otherwise a Winsock error code.
    [[nodiscard]] static DWORD resolve(std::string_view host, std::string_view service,
                                      std::vector<Endpoint>& endpoints,
                                      DWORD timeout_ms = 5000) noexcept;
};

} // namespace zeyqen::network
