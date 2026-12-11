#include <zeyqen/download/resource_probe.h>

#include <winsock2.h>
#include <windows.h>

#include <span>
#include <string>
#include <vector>

#include <zeyqen/http/content_range.h>
#include <zeyqen/http/parser.h>
#include <zeyqen/network/dns_resolver.h>
#include <zeyqen/network/socket_connection.h>
#include <zeyqen/network/winsock_runtime.h>
#include <zeyqen/platform/completion_port.h>
#include <zeyqen/tls/tls_session.h>

namespace zeyqen::download {
namespace {

std::string build_request(const http::Url& url, const ProbeOptions& options)
{
    std::string request;
    request += "GET " + url.target + " HTTP/1.1\r\n";
    request += "Host: " + url.authority() + "\r\n";
    request += "User-Agent: " + options.user_agent + "\r\n";
    request += "Accept: */*\r\n";
    request += "Accept-Encoding: identity\r\n";
    request += "Connection: close\r\n";
    request += "Range: bytes=0-1023\r\n";
    request += "\r\n";
    return request;
}

std::string header_value(const http::HttpResponseHead& head, const char* name)
{
    const http::Header* header = head.find(name);
    return header == nullptr ? std::string() : header->value;
}

void classify(http::HttpResponseParser& parser, ProbeResult& result)
{
    const http::HttpResponseHead& head = parser.head();
    const http::BodyPlan& plan = parser.body_plan();

    result.status = head.status;
    result.content_type = header_value(head, "Content-Type");
    result.etag = header_value(head, "ETag");
    result.last_modified = header_value(head, "Last-Modified");
    result.location = header_value(head, "Location");

    if (head.status == 206) {
        const auto range = http::parse_content_range(header_value(head, "Content-Range"));
        if (!range) {
            result.error = "206 without a valid Content-Range";
            return;
        }
        if (range->first != 0) {
            result.error = "206 does not start at byte 0";
            return;
        }
        result.classification = ProbeClassification::ranged;
        result.range_supported = true;
        result.total_size_known = range->total_known;
        result.total_size = range->total_known ? range->total : 0;
        return;
    }

    if (head.status == 200) {
        result.classification = ProbeClassification::whole_file;
        if (plan.framing == http::BodyFraming::content_length) {
            result.total_size_known = true;
            result.total_size = plan.content_length;
        }
        return;
    }

    if (head.status == 403) {
        result.classification = ProbeClassification::range_forbidden;
        return;
    }

    if (head.status == 416) {
        result.classification = ProbeClassification::range_not_satisfiable;
        const auto range = http::parse_content_range(header_value(head, "Content-Range"));
        if (range && range->total_known) {
            result.total_size_known = true;
            result.total_size = range->total;
        }
        return;
    }

    if (head.status >= 300 && head.status < 400) {
        result.classification = ProbeClassification::redirect;
        return;
    }

    result.classification = ProbeClassification::http_error;
}

} // namespace

ProbeResult probe(const http::Url& url, const ProbeOptions& options)
{
    ProbeResult result;
    result.final_url = url.origin() + url.target;

    network::WinsockRuntime winsock;
    if (!winsock.ok()) {
        result.error = "Winsock startup failed";
        return result;
    }

    auto completion_port = zeyqen::platform::CompletionPort::create();
    if (!completion_port) {
        result.error = "completion port creation failed";
        return result;
    }

    std::vector<network::Endpoint> endpoints;
    const DWORD dns = network::DnsResolver::resolve(url.host, std::to_string(url.port), endpoints);
    if (dns != 0 || endpoints.empty()) {
        result.error = "name resolution failed: " + std::to_string(dns);
        return result;
    }
    const network::Endpoint& endpoint = endpoints.front();

    network::SocketConnection socket;
    DWORD error = socket.open(network::family(endpoint));
    if (error == ERROR_SUCCESS) error = socket.connect(*completion_port, endpoint);
    if (error != ERROR_SUCCESS) {
        result.error = "connect failed: " + std::to_string(error);
        return result;
    }

    const bool secure = url.secure();
    tls::TlsSession tls;
    if (secure) {
        const tls::TlsError tls_error = tls.handshake(socket, url.host);
        if (!tls_error.ok()) {
            result.error = "TLS failure: " + tls_error.message();
            socket.close();
            return result;
        }
    }

    const auto send = [&](std::span<const std::byte> data) -> DWORD {
        if (!secure) return socket.send_all(data);
        const tls::TlsError tls_error = tls.send_all(socket, data);
        if (tls_error.ok()) return ERROR_SUCCESS;
        return tls_error.code != ERROR_SUCCESS ? tls_error.code : WSAECONNABORTED;
    };
    const auto receive = [&](std::span<std::byte> buffer, DWORD& received) -> DWORD {
        if (!secure) return socket.receive_some(buffer, received);
        std::size_t got = 0;
        const tls::TlsError tls_error = tls.receive_some(socket, buffer, got);
        received = static_cast<DWORD>(got);
        if (tls_error.ok()) return ERROR_SUCCESS;
        return tls_error.code != ERROR_SUCCESS ? tls_error.code : WSAECONNABORTED;
    };

    const std::string request = build_request(url, options);
    error = send(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(request.data()), request.size()));
    if (error != ERROR_SUCCESS) {
        result.error = "send failed: " + std::to_string(error);
        if (secure) tls.close(socket);
        socket.close();
        return result;
    }

    http::HttpResponseParser parser;
    std::byte buffer[16384];
    http::ParseState state = http::ParseState::need_more;
    while (state == http::ParseState::need_more) {
        DWORD received = 0;
        error = receive(std::span<std::byte>(buffer, sizeof(buffer)), received);
        if (error != ERROR_SUCCESS) {
            result.error = "receive failed: " + std::to_string(error);
            break;
        }
        if (received == 0) break;
        const http::FeedResult fed =
            parser.feed(std::span<const std::byte>(buffer, received), false);
        state = fed.state;
        if (state == http::ParseState::malformed) {
            result.error = "malformed HTTP response";
            break;
        }
    }

    if (state == http::ParseState::complete) {
        classify(parser, result);
    } else if (result.error.empty()) {
        result.error = "connection closed before the response head completed";
    }

    if (secure) tls.close(socket);
    socket.close();
    return result;
}

} // namespace zeyqen::download
