// M1.1 spike: overlapped connect/send/receive through IOCP, cancellation,
// clean close and handle-leak check over 1000 cycles.

#include <winsock2.h>
#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include <zeyqen/network/dns_resolver.h>
#include <zeyqen/network/socket_connection.h>
#include <zeyqen/network/winsock_runtime.h>
#include <zeyqen/platform/completion_port.h>

#include "test_harness.h"
#include "test_server.h"

namespace {

constexpr int kCycles = 1000;
constexpr int kWarmupCycles = 10;

DWORD process_handle_count()
{
    DWORD count = 0;
    return GetProcessHandleCount(GetCurrentProcess(), &count) ? count : 0;
}

void check_ok(DWORD error, const char* what, int line)
{
    if (error != ERROR_SUCCESS) {
        std::fprintf(stderr, "%s failed: %lu (line %d)\n", what,
                     static_cast<unsigned long>(error), line);
    }
    zeyqen::test::check(error == ERROR_SUCCESS, what, __FILE__, line);
}

#define CHECK_OK(expr, what) check_ok((expr), (what), __LINE__)

DWORD run_cycle(zeyqen::platform::CompletionPort& port, const zeyqen::network::Endpoint& target)
{
    zeyqen::network::SocketConnection connection;
    DWORD error = connection.open(zeyqen::network::family(target));
    if (error != ERROR_SUCCESS) return error;

    error = connection.connect(port, target);
    if (error != ERROR_SUCCESS) return error;

    const std::byte request[4] = {std::byte{'p'}, std::byte{'i'}, std::byte{'n'}, std::byte{'g'}};
    error = connection.send_all(std::span<const std::byte>(request, 4));
    if (error != ERROR_SUCCESS) return error;

    std::byte response[4] = {};
    DWORD received = 0;
    error = connection.receive_some(std::span<std::byte>(response, 4), received);
    if (error != ERROR_SUCCESS) return error;
    if (received != 4 || std::memcmp(request, response, 4) != 0) return ERROR_INVALID_DATA;

    connection.close();
    return ERROR_SUCCESS;
}

} // namespace

int main()
{
    zeyqen::network::WinsockRuntime winsock;
    CHECK(winsock.ok());
    if (!winsock.ok()) return 1;

    // Overlapped name resolution against a test host.
    std::vector<zeyqen::network::Endpoint> localhost;
    CHECK_OK(zeyqen::network::DnsResolver::resolve("localhost", "80", localhost), "resolve localhost");
    CHECK(!localhost.empty());

    auto completion_port = zeyqen::platform::CompletionPort::create();
    CHECK(completion_port.has_value());
    if (!completion_port) return 1;

    zeyqen::test::EchoServer server;
    CHECK(server.port() != 0);
    if (server.port() == 0) return 1;

    std::vector<zeyqen::network::Endpoint> server_endpoints;
    CHECK_OK(zeyqen::network::DnsResolver::resolve("127.0.0.1", std::to_string(server.port()),
                                                  server_endpoints),
             "resolve server endpoint");
    CHECK(!server_endpoints.empty());
    if (server_endpoints.empty()) return 1;
    const zeyqen::network::Endpoint& target = server_endpoints.front();

    for (int i = 0; i < kWarmupCycles; ++i) {
        const DWORD error = run_cycle(*completion_port, target);
        CHECK_OK(error, "warmup cycle");
        if (error != ERROR_SUCCESS) return 1;
    }

    const DWORD baseline_handles = process_handle_count();
    CHECK(baseline_handles != 0);
    int completed = 0;
    for (int i = 0; i < kCycles; ++i) {
        const DWORD error = run_cycle(*completion_port, target);
        if (error != ERROR_SUCCESS) {
            CHECK_OK(error, "cycle");
            break;
        }
        ++completed;
    }
    CHECK(completed == kCycles);
    const DWORD final_handles = process_handle_count();
    std::printf("handle count: baseline=%lu after %d cycles=%lu\n",
                static_cast<unsigned long>(baseline_handles), completed,
                static_cast<unsigned long>(final_handles));
    CHECK(final_handles <= baseline_handles + 2);

    // Cancellation: a receive with no incoming data is aborted cleanly.
    {
        zeyqen::network::SocketConnection connection;
        CHECK_OK(connection.open(zeyqen::network::family(target)), "cancel: open");
        CHECK_OK(connection.connect(*completion_port, target), "cancel: connect");

        std::byte buffer[16] = {};
        CHECK_OK(connection.submit_receive(std::span<std::byte>(buffer, sizeof(buffer))),
                 "cancel: submit receive");
        CHECK(connection.has_pending_operation());
        CHECK_OK(connection.cancel_pending(), "cancel: CancelIoEx");

        zeyqen::network::OperationResult result;
        CHECK_OK(connection.wait(result), "cancel: wait");
        CHECK(result.error == ERROR_OPERATION_ABORTED);
        connection.close();
    }

    return zeyqen::test::failures == 0 ? 0 : 1;
}
