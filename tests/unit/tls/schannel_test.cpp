// M1.2 spike: Schannel client handshake, certificate validation classes,
// record encryption/decryption over an IOCP socket.

#include <winsock2.h>
#include <windows.h>
#include <wincrypt.h>

#include <cstdio>
#include <cstring>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#include <zeyqen/network/dns_resolver.h>
#include <zeyqen/network/socket_connection.h>
#include <zeyqen/network/winsock_runtime.h>
#include <zeyqen/platform/completion_port.h>
#include <zeyqen/platform/utf.h>
#include <zeyqen/tls/tls_session.h>

#include "test_harness.h"

namespace {

struct Case {
    const char* hostname;
    zeyqen::tls::TlsErrorClass expected;
};

const Case kCases[] = {
    {"localhost", zeyqen::tls::TlsErrorClass::none},
    {"wronghost.example", zeyqen::tls::TlsErrorClass::hostname_mismatch},
    {"untrusted.test", zeyqen::tls::TlsErrorClass::untrusted_root},
    {"expired.test", zeyqen::tls::TlsErrorClass::expired},
};

} // namespace

int main()
{
    zeyqen::network::WinsockRuntime winsock;
    CHECK(winsock.ok());

    wchar_t port_buffer[16] = {};
    const DWORD port_length =
        GetEnvironmentVariableW(L"ZEYQEN_TLS_PORT", port_buffer, static_cast<DWORD>(std::size(port_buffer)));
    CHECK(port_length > 0 && port_length < static_cast<DWORD>(std::size(port_buffer)));
    if (!winsock.ok() || port_length == 0) return 1;
    const std::string port_text = zeyqen::platform::wide_to_utf8(port_buffer);

    auto completion_port = zeyqen::platform::CompletionPort::create();
    CHECK(completion_port.has_value());
    if (!completion_port) return 1;

    std::vector<zeyqen::network::Endpoint> endpoints;
    CHECK(zeyqen::network::DnsResolver::resolve("127.0.0.1", port_text, endpoints) == 0);
    CHECK(!endpoints.empty());
    if (endpoints.empty()) return 1;
    const zeyqen::network::Endpoint& target = endpoints.front();

    const std::string ca_path = std::string(ZEYQEN_TEST_CERT_DIR) + "\\ca.der";
    const std::wstring wide_ca = zeyqen::platform::utf8_to_wide(ca_path);
    HCERTSTORE ca = CertOpenStore(CERT_STORE_PROV_FILENAME_W, X509_ASN_ENCODING, 0,
                                  CERT_STORE_OPEN_EXISTING_FLAG | CERT_STORE_READONLY_FLAG,
                                  wide_ca.c_str());
    CHECK(ca != nullptr);
    if (ca == nullptr) return 1;

    for (const Case& test : kCases) {
        zeyqen::network::SocketConnection connection;
        DWORD error = connection.open(zeyqen::network::family(target));
        if (error == ERROR_SUCCESS) error = connection.connect(*completion_port, target);
        CHECK(error == ERROR_SUCCESS);
        if (error != ERROR_SUCCESS) continue;

        zeyqen::tls::TlsSession session;
        const zeyqen::tls::TlsError tls_error = session.handshake(connection, test.hostname, ca);
        std::printf("case %-20s -> %s\n", test.hostname,
                    tls_error.ok() ? "ok" : tls_error.message().c_str());
        CHECK(tls_error.classification == test.expected);

        if (tls_error.ok()) {
            const std::byte request[4] = {static_cast<std::byte>('p'), static_cast<std::byte>('i'),
                                          static_cast<std::byte>('n'), static_cast<std::byte>('g')};
            CHECK(session.send_all(connection, std::span<const std::byte>(request, 4)).ok());

            std::byte response[4] = {};
            std::size_t total = 0;
            while (total < sizeof(response)) {
                std::size_t received = 0;
                const zeyqen::tls::TlsError receive_error = session.receive_some(
                    connection, std::span<std::byte>(response + total, sizeof(response) - total),
                    received);
                CHECK(receive_error.ok());
                if (!receive_error.ok() || received == 0) break;
                total += received;
            }
            CHECK(total == 4);
            CHECK(std::memcmp(request, response, 4) == 0);
            session.close(connection);
        }
        connection.close();
    }

    CertCloseStore(ca, 0);
    return zeyqen::test::failures == 0 ? 0 : 1;
}
