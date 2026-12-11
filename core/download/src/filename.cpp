#include <zeyqen/download/filename.h>

#include <algorithm>
#include <array>

namespace zeyqen::download {
namespace {

bool is_reserved_name(std::string_view name)
{
    static constexpr std::array<const char*, 22> kReserved = {
        "CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
        "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
    };
    std::string stem(name);
    const std::size_t dot = stem.find('.');
    if (dot != std::string::npos) stem.resize(dot);
    for (char& c : stem) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    for (const char* reserved : kReserved) {
        if (stem == reserved) return true;
    }
    return false;
}

} // namespace

std::string basename_from_target(std::string_view target)
{
    const std::size_t query = target.find_first_of("?#");
    if (query != std::string_view::npos) target = target.substr(0, query);
    while (!target.empty() && target.back() == '/') target.remove_suffix(1);
    const std::size_t slash = target.rfind('/');
    const std::string_view name =
        slash == std::string_view::npos ? target : target.substr(slash + 1);
    return std::string(name);
}

std::string sanitize_filename(std::string_view name, std::string_view fallback)
{
    std::string out;
    out.reserve(std::min<std::size_t>(name.size(), 255));
    for (const char c : name) {
        const unsigned char value = static_cast<unsigned char>(c);
        if (value < 0x20 || value == 0x7f) continue;
        switch (c) {
        case '<': case '>': case ':': case '"': case '/': case '\\': case '|': case '?': case '*':
            out.push_back('_');
            break;
        default:
            out.push_back(c);
        }
        if (out.size() >= 255) break;
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    if (out.empty() || out == "." || out == ".." || is_reserved_name(out)) {
        out = std::string(fallback);
        if (is_reserved_name(out)) out = "_" + out;
    }
    return out;
}

} // namespace zeyqen::download
