// ZEYQEN command-line client.
//
// The foreground download runs in this process; durable state lets a later
// `resume` continue from the journal. A running download is paused with
// Ctrl+C. Cross-process pause/cancel arrives with the IPC server (M5/M6).

#include <winsock2.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include <zeyqen/common/version.h>
#include <zeyqen/download/engine.h>
#include <zeyqen/download/state_paths.h>
#include <zeyqen/platform/utf.h>

#include "tui.h"

namespace {

enum ExitCode : int {
    kOk = 0,
    kUsage = 2,
    kFailed = 3,
    kPaused = 4,
    kCancelled = 5,
};

std::atomic<bool>* g_pause_flag = nullptr;

BOOL WINAPI console_handler(DWORD type)
{
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT) {
        if (g_pause_flag != nullptr) g_pause_flag->store(true);
        return TRUE;
    }
    return FALSE;
}

std::string narrow(const wchar_t* text)
{
    return zeyqen::platform::wide_to_utf8(text == nullptr ? L"" : text);
}

std::string json_escape(std::string_view text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buffer[8] = {};
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                out += buffer;
            } else {
                out.push_back(c);
            }
        }
    }
    return out;
}

std::string human_size(std::uint64_t bytes)
{
    static constexpr const char* kUnits[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[64] = {};
    std::snprintf(buffer, sizeof(buffer), "%.2f %s", value, kUnits[unit]);
    return buffer;
}

bool parse_size(const std::string& text, std::uint64_t& value)
{
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(text.c_str(), &end, 10);
    if (end == text.c_str()) return false;
    std::uint64_t multiplier = 1;
    const std::string suffix(end);
    if (suffix == "k" || suffix == "K") multiplier = 1024;
    else if (suffix == "m" || suffix == "M") multiplier = 1024 * 1024;
    else if (suffix == "g" || suffix == "G") multiplier = 1024ull * 1024 * 1024;
    else if (!suffix.empty()) return false;
    value = static_cast<std::uint64_t>(parsed) * multiplier;
    return true;
}

void print_usage()
{
    std::printf(
        "ZEYQEN %s - download manager for Windows\n\n"
        "usage:\n"
        "  zeyqen add <url> [--dir <path>] [--name <file>] [--connections N]\n"
        "                  [--limit <bytes/s>] [--json]\n"
        "  zeyqen list [--json]\n"
        "  zeyqen status <id> [--json]\n"
        "  zeyqen resume <id> [--json]\n"
        "  zeyqen cancel <id>\n"
        "  zeyqen tui [--once]\n"
        "  zeyqen --version\n\n"
        "Ctrl+C pauses a running download and saves its state; resume continues it.\n",
        std::string(zeyqen::common::kVersion).c_str());
}

void print_progress(const zeyqen::download::JobStatus& status)
{
    const double percent = status.total == 0
                               ? 0.0
                               : 100.0 * static_cast<double>(status.downloaded) /
                                     static_cast<double>(status.total);
    std::printf("\r%-10s %5.1f%%  %s / %s  %s/s  streams=%u   ",
                zeyqen::download::to_string(status.state), percent,
                human_size(status.downloaded).c_str(),
                status.total == 0 ? "?" : human_size(status.total).c_str(),
                human_size(status.bytes_per_second).c_str(), status.streams);
    std::fflush(stdout);
    if (status.state == zeyqen::download::JobState::completed ||
        status.state == zeyqen::download::JobState::failed ||
        status.state == zeyqen::download::JobState::paused ||
        status.state == zeyqen::download::JobState::cancelled) {
        std::printf("\n");
    }
}

int run_download(const zeyqen::download::JobOptions& options, bool as_json, bool resume,
                 const zeyqen::download::DownloadId& id)
{
    zeyqen::download::JobControl control;
    g_pause_flag = &control.pause;
    SetConsoleCtrlHandler(console_handler, TRUE);

    const auto observer = [as_json](const zeyqen::download::JobStatus& status) {
        if (!as_json) print_progress(status);
    };

    zeyqen::download::DownloadId target = id;
    const DWORD result = resume
                             ? zeyqen::download::resume_download(id, control, observer)
                             : zeyqen::download::add_download(options, control, observer, target);
    SetConsoleCtrlHandler(console_handler, FALSE);
    g_pause_flag = nullptr;

    if (as_json) {
        std::printf("{\"schema\":1,\"command\":\"%s\",\"ok\":%s,\"error\":%lu}\n",
                    resume ? "resume" : "add", result == ERROR_SUCCESS ? "true" : "false",
                    static_cast<unsigned long>(result));
    } else if (result != ERROR_SUCCESS) {
        std::printf("download stopped: error %lu\n", static_cast<unsigned long>(result));
    }

    switch (result) {
    case ERROR_SUCCESS: return kOk;
    case ERROR_REQUEST_ABORTED: return kPaused;
    case ERROR_CANCELLED: return kCancelled;
    default: return kFailed;
    }
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    std::vector<std::string> args;
    args.reserve(static_cast<std::size_t>(argc));
    for (int i = 0; i < argc; ++i) args.push_back(narrow(argv[i]));

    if (argc < 2) {
        print_usage();
        return kUsage;
    }

    const std::string command = args[1];
    if (command == "--version" || command == "-v") {
        std::printf("%s (%s)\n", std::string(zeyqen::common::version_string()).c_str(),
                    std::string(zeyqen::common::build_info()).c_str());
        return kOk;
    }
    if (command == "--help" || command == "-h" || command == "help") {
        print_usage();
        return kOk;
    }
    if (command == "tui") {
        return zeyqen::app::run_tui(argc > 2 && std::string(args[2]) == "--once");
    }

    bool as_json = false;
    std::string positional;
    std::string directory;
    std::string name;
    std::uint32_t connections = 0;
    std::uint64_t limit = 0;
    for (std::size_t i = 2; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--json") {
            as_json = true;
        } else if (arg == "--dir" && i + 1 < args.size()) {
            directory = args[++i];
        } else if (arg == "--name" && i + 1 < args.size()) {
            name = args[++i];
        } else if (arg == "--connections" && i + 1 < args.size()) {
            connections = static_cast<std::uint32_t>(std::strtoul(args[++i].c_str(), nullptr, 10));
        } else if (arg == "--limit" && i + 1 < args.size()) {
            if (!parse_size(args[++i], limit)) {
                std::fprintf(stderr, "invalid --limit value\n");
                return kUsage;
            }
        } else if (positional.empty()) {
            positional = arg;
        } else {
            std::fprintf(stderr, "unexpected argument: %s\n", arg.c_str());
            return kUsage;
        }
    }

    if (command == "add") {
        if (positional.empty()) {
            std::fprintf(stderr, "add requires a URL\n");
            return kUsage;
        }
        zeyqen::download::JobOptions options;
        options.url = positional;
        options.preferred_name = name;
        options.connections = connections;
        options.speed_limit = limit;
        wchar_t current[MAX_PATH] = {};
        GetCurrentDirectoryW(MAX_PATH, current);
        options.destination_directory = directory.empty()
                                            ? std::wstring(current)
                                            : zeyqen::platform::utf8_to_wide(directory);
        zeyqen::download::DownloadId id{};
        return run_download(options, as_json, false, id);
    }

    if (command == "list") {
        std::vector<zeyqen::download::DownloadSummary> downloads;
        const DWORD result = zeyqen::download::list_downloads(downloads);
        if (as_json) {
            std::printf("{\"schema\":1,\"command\":\"list\",\"ok\":%s,\"downloads\":[",
                        result == ERROR_SUCCESS ? "true" : "false");
            for (std::size_t i = 0; i < downloads.size(); ++i) {
                const auto& item = downloads[i];
                std::printf("%s{\"id\":\"%s\",\"state\":\"%s\",\"downloaded\":%llu,\"total\":%llu,"
                            "\"name\":\"%s\"}",
                            i == 0 ? "" : ",", zeyqen::download::download_id_to_string(item.id).c_str(),
                            zeyqen::download::to_string(item.state),
                            static_cast<unsigned long long>(item.downloaded),
                            static_cast<unsigned long long>(item.total),
                            json_escape(item.basename).c_str());
            }
            std::printf("]}\n");
        } else if (downloads.empty()) {
            std::printf("no downloads\n");
        } else {
            for (const auto& item : downloads) {
                std::printf("%s  %-10s %s / %s  %s\n",
                            zeyqen::download::download_id_to_string(item.id).c_str(),
                            zeyqen::download::to_string(item.state),
                            human_size(item.downloaded).c_str(),
                            item.total == 0 ? "?" : human_size(item.total).c_str(),
                            item.basename.c_str());
            }
        }
        return result == ERROR_SUCCESS ? kOk : kFailed;
    }

    zeyqen::download::DownloadId id{};
    if (command == "status" || command == "resume" || command == "cancel") {
        if (!zeyqen::download::download_id_from_string(positional, id)) {
            std::fprintf(stderr, "%s requires a 32-character download ID\n", command.c_str());
            return kUsage;
        }
        if (command == "status") {
            zeyqen::download::DownloadSummary summary;
            const DWORD result = zeyqen::download::download_status(id, summary);
            if (result != ERROR_SUCCESS) {
                std::fprintf(stderr, "no download state for that ID\n");
                return kFailed;
            }
            if (as_json) {
                std::printf("{\"schema\":1,\"command\":\"status\",\"ok\":true,\"download\":"
                            "{\"id\":\"%s\",\"state\":\"%s\",\"downloaded\":%llu,\"total\":%llu,"
                            "\"name\":\"%s\"}}\n",
                            positional.c_str(), zeyqen::download::to_string(summary.state),
                            static_cast<unsigned long long>(summary.downloaded),
                            static_cast<unsigned long long>(summary.total),
                            json_escape(summary.basename).c_str());
            } else {
                std::printf("%s  %s  %s / %s  %s\n", positional.c_str(),
                            zeyqen::download::to_string(summary.state),
                            human_size(summary.downloaded).c_str(),
                            summary.total == 0 ? "?" : human_size(summary.total).c_str(),
                            summary.basename.c_str());
            }
            return kOk;
        }
        if (command == "resume") return run_download({}, as_json, true, id);
        const DWORD result = zeyqen::download::cancel_download(id);
        std::printf(result == ERROR_SUCCESS ? "cancelled\n" : "cancel failed\n");
        return result == ERROR_SUCCESS ? kOk : kFailed;
    }

    print_usage();
    return kUsage;
}
