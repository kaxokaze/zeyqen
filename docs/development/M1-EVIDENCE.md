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
