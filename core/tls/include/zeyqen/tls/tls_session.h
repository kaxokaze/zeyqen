#pragma once

#include <windows.h>
#include <wincrypt.h>

#define SECURITY_WIN32
#include <sspi.h>

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include <zeyqen/network/socket_connection.h>
#include <zeyqen/tls/tls_error.h>

namespace zeyqen::tls {

// Client-side Schannel TLS session over an established IOCP socket.
//
// Certificate validation is manual: the handshake completes and the peer
// certificate is checked against the OS trust store (plus an optional anchor
// store for tests), including hostname and validity time, so failures are
// classified precisely.
class TlsSession {
public:
    TlsSession() noexcept;
    ~TlsSession();

    TlsSession(const TlsSession&) = delete;
    TlsSession& operator=(const TlsSession&) = delete;

    // Performs the client handshake. extra_anchor may provide additional
    // trusted roots (tests); nullptr uses the OS store only.
    [[nodiscard]] TlsError handshake(network::SocketConnection& socket,
                                     std::string_view hostname,
                                     HCERTSTORE extra_anchor = nullptr) noexcept;

    // Encrypts and sends all bytes.
    [[nodiscard]] TlsError send_all(network::SocketConnection& socket,
                                   std::span<const std::byte> data) noexcept;

    // Receives plaintext. received == 0 with ok() means a clean TLS close.
    [[nodiscard]] TlsError receive_some(network::SocketConnection& socket,
                                       std::span<std::byte> buffer,
                                       std::size_t& received) noexcept;

    // Best-effort close_notify, then releases the security context.
    void close(network::SocketConnection& socket) noexcept;

private:
    [[nodiscard]] bool acquire_credentials() noexcept;

    CredHandle credentials_{};
    bool credentials_valid_ = false;
    CtxtHandle context_{};
    bool context_valid_ = false;
    SecPkgContext_StreamSizes sizes_{};
    std::vector<std::byte> incoming_;
    std::vector<std::byte> plaintext_;
};

} // namespace zeyqen::tls
