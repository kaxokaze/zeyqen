#pragma once

#include <windows.h>
#include <wincrypt.h>

#include <string_view>

#include <zeyqen/tls/tls_error.h>

namespace zeyqen::tls {

// Validates a server certificate: chain to the OS trust store (plus an
// optional anchor store used by tests), server-auth usage, validity time and
// hostname. Returns TlsErrorClass::none when the certificate is acceptable.
[[nodiscard]] TlsErrorClass verify_server_certificate(PCCERT_CONTEXT certificate,
                                                     std::string_view hostname,
                                                     HCERTSTORE extra_anchor) noexcept;

} // namespace zeyqen::tls
