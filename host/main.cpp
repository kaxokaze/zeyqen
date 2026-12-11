// zeyqen-host.exe: Native Messaging courier between the browser extension and
// the long-lived core. It contains no download engine and no download state.
//
// Protocol: 4-byte little-endian length prefix + UTF-8 JSON, both directions.
// The host validates the calling origin, forwards the request over the core's
// named pipe and returns the core's response. Any failure returns
// core_unavailable so the extension keeps the browser download.

#include <winsock2.h>
#include <windows.h>

#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include <zeyqen/common/version.h>
#include <zeyqen/platform/utf.h>

#include "caller_validation.h"
#include "core_pipe_client.h"
#include "native_messaging.h"

namespace {

constexpr const char* kCoreUnavailable = "{\"v\":1,\"ok\":false,\"error\":\"core_unavailable\"}";
constexpr const char* kCallerRejected = "{\"v\":1,\"ok\":false,\"error\":\"caller_rejected\"}";

std::string trim(std::string text)
{
    while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ')) {
        text.pop_back();
    }
    std::size_t start = 0;
    while (start < text.size() && (text[start] == ' ' || text[start] == '\t')) ++start;
    return text.substr(start);
}

std::vector<std::string> load_allowed_origins()
{
    std::vector<std::string> allowed;

    // Test/development override.
    wchar_t override_buffer[1024] = {};
    const DWORD override_length =
        GetEnvironmentVariableW(L"ZEYQEN_ALLOWED_ORIGINS", override_buffer,
                                static_cast<DWORD>(std::size(override_buffer)));
    std::string source;
    if (override_length > 0 && override_length < std::size(override_buffer)) {
        source = zeyqen::platform::wide_to_utf8(
            std::wstring_view(override_buffer, override_length));
    } else {
        wchar_t base[MAX_PATH] = {};
        const DWORD base_length = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        if (base_length == 0 || base_length >= MAX_PATH) return allowed;
        const std::wstring path = std::wstring(base, base_length) + L"\\ZEYQEN\\allowed_origins.txt";
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return allowed;
        char buffer[4096] = {};
        DWORD read = 0;
        ReadFile(file, buffer, sizeof(buffer) - 1, &read, nullptr);
        CloseHandle(file);
        source.assign(buffer, read);
    }

    std::size_t position = 0;
    while (position < source.size()) {
        const std::size_t end = source.find('\n', position);
        const std::string line =
            trim(source.substr(position, end == std::string::npos ? std::string::npos : end - position));
        if (!line.empty() && line[0] != '#') allowed.push_back(line);
        if (end == std::string::npos) break;
        position = end + 1;
    }
    return allowed;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (input == INVALID_HANDLE_VALUE || output == INVALID_HANDLE_VALUE) return 1;

    const std::string origin =
        argc > 1 ? zeyqen::platform::wide_to_utf8(argv[1]) : std::string();
    const std::vector<std::string> allowed = load_allowed_origins();
    if (!zeyqen::host::is_allowed_origin(origin, allowed)) {
        (void)zeyqen::host::write_text(output, kCallerRejected);
        return 1;
    }

    for (;;) {
        std::vector<std::byte> request;
        DWORD error = zeyqen::host::read_message(input, request);
        if (error == ERROR_HANDLE_EOF) return 0;
        if (error != ERROR_SUCCESS) return 1;

        std::vector<std::byte> response;
        error = zeyqen::host::submit_to_core(request, response);
        if (error != ERROR_SUCCESS) {
            error = zeyqen::host::write_text(output, kCoreUnavailable);
        } else {
            error = zeyqen::host::write_message(output, response);
        }
        if (error != ERROR_SUCCESS) return 1;
    }
}
