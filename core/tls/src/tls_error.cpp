#include <zeyqen/tls/tls_error.h>

#define SECURITY_WIN32
#include <sspi.h>

#include <cstdio>

namespace zeyqen::tls {
namespace {

std::string narrow(const wchar_t* text)
{
    if (text == nullptr) return {};
    const int length =
        WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) return {};
    std::string out(static_cast<std::size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), length, nullptr, nullptr);
    return out;
}

std::string system_message(DWORD code)
{
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    if (length == 0 || buffer == nullptr) return {};
    std::string message = narrow(buffer);
    LocalFree(buffer);
    while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
        message.pop_back();
    }
    return message;
}

const char* class_name(TlsErrorClass classification) noexcept
{
    switch (classification) {
    case TlsErrorClass::none: return "none";
    case TlsErrorClass::untrusted_root: return "untrusted_root";
    case TlsErrorClass::expired: return "expired";
    case TlsErrorClass::hostname_mismatch: return "hostname_mismatch";
    case TlsErrorClass::protocol: return "protocol";
    case TlsErrorClass::connection: return "connection";
    case TlsErrorClass::other: return "other";
    }
    return "other";
}

} // namespace

TlsErrorClass classify_security_status(long security_status) noexcept
{
    switch (static_cast<unsigned long>(security_status)) {
    case SEC_E_UNTRUSTED_ROOT:
    case CERT_E_UNTRUSTEDROOT:
    case CERT_E_CHAINING:
    case SEC_E_CERT_UNKNOWN:
        return TlsErrorClass::untrusted_root;
    case SEC_E_CERT_EXPIRED:
    case CERT_E_EXPIRED:
        return TlsErrorClass::expired;
    case SEC_E_WRONG_PRINCIPAL:
    case CERT_E_CN_NO_MATCH:
    case CERT_E_WRONG_USAGE:
        return TlsErrorClass::hostname_mismatch;
    case SEC_E_INVALID_TOKEN:
    case SEC_E_MESSAGE_ALTERED:
    case SEC_E_DECRYPT_FAILURE:
    case SEC_E_ENCRYPT_FAILURE:
    case SEC_E_ILLEGAL_MESSAGE:
    case SEC_E_UNSUPPORTED_FUNCTION:
        return TlsErrorClass::protocol;
    default:
        return TlsErrorClass::other;
    }
}

std::string TlsError::message() const
{
    std::string out = class_name(classification);
    if (code != ERROR_SUCCESS) {
        char number[32] = {};
        std::snprintf(number, sizeof(number), " win32=%lu", static_cast<unsigned long>(code));
        out += number;
        const std::string text = system_message(code);
        if (!text.empty()) out += " (" + text + ")";
    }
    if (security_status != 0) {
        char number[32] = {};
        std::snprintf(number, sizeof(number), " sspi=0x%08lx",
                      static_cast<unsigned long>(security_status));
        out += number;
    }
    return out;
}

} // namespace zeyqen::tls
