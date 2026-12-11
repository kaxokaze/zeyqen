#include <zeyqen/network/dns_resolver.h>

#include <winsock2.h>
#include <ws2tcpip.h>

#include <cstring>
#include <string>

namespace zeyqen::network {
namespace {

std::wstring widen(std::string_view text)
{
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                          static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring out(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length);
    return out;
}

} // namespace

DWORD DnsResolver::resolve(std::string_view host, std::string_view service,
                           std::vector<Endpoint>& endpoints, DWORD timeout_ms) noexcept
{
    endpoints.clear();

    const std::wstring wide_host = widen(host);
    const std::wstring wide_service = widen(service);

    ADDRINFOEXW hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    PADDRINFOEXW result = nullptr;
    OVERLAPPED overlapped{};
    const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (event == nullptr) return GetLastError();
    overlapped.hEvent = event;

    // The cancel handle is owned by the system once the request completes;
    // it is not closed here (see the GetAddrInfoExW reference sample).
    HANDLE cancel = nullptr;
    DWORD error = GetAddrInfoExW(wide_host.c_str(),
                                wide_service.empty() ? nullptr : wide_service.c_str(), NS_DNS,
                                nullptr, &hints, &result, nullptr, &overlapped, nullptr, &cancel);

    if (error == WSA_IO_PENDING) {
        if (WaitForSingleObject(event, timeout_ms) == WAIT_TIMEOUT) {
            GetAddrInfoExCancel(&cancel);
            WaitForSingleObject(event, INFINITE);
        }
        error = GetAddrInfoExOverlappedResult(&overlapped);
    }

    if (error == 0) {
        for (const ADDRINFOEXW* entry = result; entry != nullptr; entry = entry->ai_next) {
            if (entry->ai_addr == nullptr || entry->ai_addrlen > sizeof(sockaddr_storage)) continue;
            Endpoint endpoint;
            std::memcpy(&endpoint.address, entry->ai_addr, entry->ai_addrlen);
            endpoint.length = static_cast<int>(entry->ai_addrlen);
            endpoints.push_back(endpoint);
        }
    }

    if (result != nullptr) FreeAddrInfoExW(result);
    CloseHandle(event);
    return error;
}

} // namespace zeyqen::network
