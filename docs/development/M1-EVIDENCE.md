# M1 Evidence Log

Executed M1 tasks. A task is `VERIFIED` only when the listed commands were run
and their results observed.

## Environment

Same as `M0-EVIDENCE.md`: Windows 10 22H2 (10.0.19045), x64, MSVC 14.44,
CMake 4.4.4, Ninja 1.13.2.

---

## M1.1 — Winsock and IOCP spike

```text
Task ID:            M1.1
Goal:               RAII Winsock/IOCP layer; overlapped DNS; ConnectEx;
                    send/receive; cancel and safe close; 1000 cycles without
                    handle leaks.
Files changed:      CMakeLists.txt
                    core/platform/windows/{CMakeLists.txt,
                      include/zeyqen/platform/{unique_handle,completion_port}.h,
                      src/completion_port.cpp}
                    core/network/{CMakeLists.txt,
                      include/zeyqen/network/{winsock_runtime,unique_socket,endpoint,
                        dns_resolver,socket_connection}.h,
                      src/{winsock_runtime,endpoint,dns_resolver,socket_connection}.cpp}
                    tests/unit/CMakeLists.txt
                    tests/unit/network/{iocp_socket_test.cpp,test_server.h,test_server.cpp}
Design decision:    - One IOCP port, one owner per socket; each pending
                      operation carries its OWNER key (the connection object).
                    - All sockets are WSASocket(..., WSA_FLAG_OVERLAPPED) and are
                      associated with the port before ConnectEx.
                    - ConnectEx requires a bound socket; bind to any address
                      before connecting.
                    - DNS uses GetAddrInfoExW with an overlapped request and a
                      manual-reset event. The wait is bounded (5 s); on timeout
                      the request is cancelled with GetAddrInfoExCancel and
                      drained. The cancel handle is system-owned and is not
                      closed (per the Microsoft reference sample).
                    - The blocking wait in DnsResolver::resolve is temporary
                      until the serial control executor dispatches completions.
                    - close() cancels and drains the aborted completion before
                      closesocket, because the OVERLAPPED lives in the object.
Tests added:        iocp_socket_test:
                      - DNS resolve of "localhost" returns at least one endpoint.
                      - 10 warm-up cycles, then 1000 connect/send/receive/close
                        cycles with byte-exact echo verification.
                      - GetProcessHandleCount before/after must not grow.
                      - Pending receive cancelled: completion carries
                        ERROR_OPERATION_ABORTED, then clean close.
Commands run:       cmake --preset debug && cmake --build --preset debug
                    ctest --preset debug
                    cmake --preset release && cmake --build --preset release
                    ctest --preset release
                    .\build\debug\tests\unit\zeyqen_tests_network.exe
Results:            Debug: 4/4 tests passed. Release: 4/4 tests passed.
                    Handle count: baseline=104 after 1000 cycles=104 (no growth).
                    Exit code 0 from the network test binary.
Known limits:       - DNS wait blocks the calling thread until the control
                      executor exists; it is not yet dispatched through IOCP.
                    - TLS (Schannel) and the HTTP parser are not implemented.
                    - The test peer is a blocking echo server, not an overlapped
                      AcceptEx server; accept-side IOCP arrives with the engine.
                    - Happy Eyeballs, TTL cache and interface selection are later
                      planner work, not part of this spike.
Risk introduced:    None. New module, no product path yet.
Next smallest task: M1.2 Schannel spike.
```

---

## M1.2 — Schannel TLS spike

```text
Task ID:            M1.2
Goal:               Client TLS handshake over the IOCP socket; certificate
                    validation with distinguishable failures; encrypt/decrypt.
Files changed:      CMakeLists.txt
                    core/platform/windows/{CMakeLists.txt,
                      include/zeyqen/platform/utf.h, src/utf.cpp}
                    core/tls/{CMakeLists.txt,
                      include/zeyqen/tls/{tls_error,certificate_verifier,tls_session}.h,
                      src/{tls_error,certificate_verifier,tls_session}.cpp}
                    tests/unit/CMakeLists.txt
                    tests/unit/tls/schannel_test.cpp
                    tests/data/tls/* (test-only keys and certificates)
                    tools/scripts/gen-test-certs.ps1
                    harness/{tls-origin.mjs,tls-run.mjs}
Design decision:    - SCHANNEL_CRED with SCH_CRED_MANUAL_CRED_VALIDATION and
                      SCH_CRED_NO_DEFAULT_CREDS; the module validates the chain,
                      validity time and hostname itself so failures are classified
                      (untrusted_root, expired, hostname_mismatch).
                    - CertGetCertificateChain against the OS store plus an optional
                      anchor store. The chain engine does not trust an additional
                      store's root, so an explicit anchor match clears only that bit
                      before the OS SSL policy checks hostname and time.
                    - ISC_REQ_ALLOCATE_MEMORY must be passed on EVERY
                      InitializeSecurityContext call, not only the first; otherwise
                      the second call fails with SEC_E_INSUFFICIENT_MEMORY.
                    - Test certificates are generated by one script and committed
                      as test-only material; the TLS origin selects a certificate by
                      SNI so each failure class is one client target name.
Tests added:        schannel_test (via harness/tls-run.mjs + tls-origin.mjs):
                      localhost            -> handshake ok, echo round-trip
                      wronghost.example    -> hostname_mismatch
                      untrusted.test       -> untrusted_root
                      expired.test         -> expired
Commands run:       .\tools\scripts\gen-test-certs.ps1
                    cmake --build --preset debug && ctest --preset debug
                    cmake --build --preset release && ctest --preset release
Results:            Debug: 5/5 tests passed. Release: 5/5 tests passed.
Known limits:       - ALPN is not set yet (HTTP/1.1 only in v1.0; needed by M1.3/M1.4).
                    - Renegotiation is rejected, not handled.
                    - The handshake waits on the calling thread; ownership by the
                      control executor arrives in M4/M5.
                    - Protocol version and cipher are chosen by Schannel.
Risk introduced:    Test-only private keys are committed under tests/data/tls;
                    they are clearly marked and must never be used elsewhere.
Next smallest task: M1.3 HTTP parser.
```

---

## M1.3 / M1.4 — HTTP parser, URL, resource probe

```text
Task ID:            M1.3, M1.4
Goal:               Bounded incremental HTTP/1.x head parser, Content-Range,
                    chunked decoder, strict URL parser and a ranged resource probe.
Files changed:      CMakeLists.txt
                    core/http/{CMakeLists.txt,
                      include/zeyqen/http/{response_head,parser,content_range,
                        chunked_decoder,url}.h,
                      src/{parser,content_range,chunked_decoder,url}.cpp}
                    core/download/{CMakeLists.txt,
                      include/zeyqen/download/resource_probe.h,
                      src/resource_probe.cpp}
                    tests/unit/CMakeLists.txt
                    tests/unit/http/http_parser_test.cpp
                    tests/unit/download/probe_test.cpp
                    harness/http-run.mjs
Design decision:    - The parser is pure and incremental: no sockets, clock or
                      global state; the header block is bounded (8 KiB status
                      line, 64 KiB headers, 128 headers).
                    - Duplicate Content-Length is accepted only when identical;
                      Transfer-Encoding + Content-Length is rejected (smuggling);
                      only chunked transfer coding is accepted.
                    - Obsolete line folding, whitespace before the colon and
                      bare-LF line endings are rejected.
                    - Chunked decoding streams into a caller buffer; size lines
                      and trailers are bounded.
                    - URLs are strict absolute http/https; userinfo is rejected.
                    - The resource probe lives in zeyqen_download (it depends on
                      network, TLS and HTTP) and classifies 206/200/403/416,
                      capturing validators and totals.
Tests added:        http_parser_test: valid/invalid heads, incremental
                      equivalence at several step sizes, Content-Range cases,
                      URL cases, chunked cases, seeded property loop (5000 random
                      inputs for parser and decoder).
                    probe_S01/S06/S07/S08: classification against harness shims.
Commands run:       cmake --build --preset debug && ctest --preset debug
                    cmake --build --preset release && ctest --preset release
Results:            Debug: 10/10 tests passed. Release: 10/10 tests passed.
Known limits:       - No proxy resolution yet (WinHTTP comes with the proxy module).
                    - No redirect following in the probe; a 3xx is classified and
                      Location parsed.
                    - No socket timeouts yet.
                    - HTTPS probe path is implemented but tested only through the
                      TLS module tests, not end-to-end with an HTTP origin.
Risk introduced:    None.
Next smallest task: M2.1 volume capability probe.
```
