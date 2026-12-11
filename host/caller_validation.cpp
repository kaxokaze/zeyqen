#include "caller_validation.h"

namespace zeyqen::host {
namespace {

constexpr std::string_view kPrefix = "chrome-extension://";

bool valid_extension_id(std::string_view id) noexcept
{
    if (id.size() != 32) return false;
    for (const char c : id) {
        if (c < 'a' || c > 'p') return false;
    }
    return true;
}

} // namespace

std::string extension_id_from_origin(std::string_view origin) noexcept
{
    if (origin.size() < kPrefix.size() + 1) return {};
    if (origin.substr(0, kPrefix.size()) != kPrefix) return {};
    std::string_view rest = origin.substr(kPrefix.size());
    if (!rest.empty() && rest.back() == '/') rest.remove_suffix(1);
    if (!valid_extension_id(rest)) return {};
    return std::string(rest);
}

bool is_allowed_origin(std::string_view origin, const std::vector<std::string>& allowed) noexcept
{
    const std::string id = extension_id_from_origin(origin);
    if (id.empty()) return false;
    for (const std::string& candidate : allowed) {
        if (candidate == id) return true;
    }
    return false;
}

} // namespace zeyqen::host
