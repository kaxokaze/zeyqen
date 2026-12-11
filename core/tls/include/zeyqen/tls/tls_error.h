#pragma once

#include <windows.h>

#include <string>

namespace zeyqen::tls {

// Stable classification of a TLS failure, independent of the raw code.
enum class TlsErrorClass {
    none,
    untrusted_root,
    expired,
    hostname_mismatch,
    protocol,
    connection,
    other,
};

struct TlsError {
    // Win32 or Winsock error when the failure came from the socket layer.
    DWORD code = ERROR_SUCCESS;
    // SECURITY_STATUS from SSPI when the failure came from Schannel.
    long security_status = 0;
    TlsErrorClass classification = TlsErrorClass::none;

    [[nodiscard]] bool ok() const noexcept { return classification == TlsErrorClass::none; }

    // Human-readable message for logs. Never includes secrets.
    [[nodiscard]] std::string message() const;
};

// Maps a Schannel/SSPI status to a stable class.
[[nodiscard]] TlsErrorClass classify_security_status(long security_status) noexcept;

} // namespace zeyqen::tls
