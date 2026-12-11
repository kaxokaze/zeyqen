// Terminal UI client.
//
// It reads durable download state (the same files the engine owns) and never
// holds download state itself: the engine keeps running in its own process.
// Without the IPC server (M5/M6 follow-up) the UI can resume or cancel
// downloads that are not currently running, but cannot pause a live one.

#include "tui.h"

#include <winsock2.h>
#include <windows.h>
#include <conio.h>

#include <cstdio>
#include <string>
#include <vector>

#include <zeyqen/download/engine.h>
#include <zeyqen/download/state_paths.h>

namespace zeyqen::app {
namespace {

constexpr int kEnter = 13;

struct ViewModel {
    std::vector<download::DownloadSummary> downloads;
    std::size_t selected = 0;
    bool details = false;
};

void load(ViewModel& model)
{
    (void)download::list_downloads(model.downloads);
    if (model.downloads.empty()) model.selected = 0;
    else if (model.selected >= model.downloads.size()) model.selected = model.downloads.size() - 1;
}

std::string human(std::uint64_t bytes)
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

void render(const ViewModel& model, bool ansi)
{
    if (ansi) std::printf("\x1b[2J\x1b[H");
    std::printf("ZEYQEN  downloads (q quit, up/down select, enter details, r resume, c cancel)\n\n");
    if (model.downloads.empty()) {
        std::printf("  no downloads\n");
    } else {
        for (std::size_t i = 0; i < model.downloads.size(); ++i) {
            const auto& item = model.downloads[i];
            const char* marker = i == model.selected ? ">" : " ";
            std::printf("%s %-10s %8s / %-8s  %s\n", marker,
                        download::to_string(item.state), human(item.downloaded).c_str(),
                        item.total == 0 ? "?" : human(item.total).c_str(), item.basename.c_str());
        }
    }
    if (model.details && !model.downloads.empty()) {
        const auto& item = model.downloads[model.selected];
        std::printf("\n-- details --\n");
        std::printf("  id:        %s\n", download::download_id_to_string(item.id).c_str());
        std::printf("  state:     %s\n", download::to_string(item.state));
        std::printf("  url:       %s\n", item.url.c_str());
        std::printf("  name:      %s\n", item.basename.c_str());
        std::printf("  progress:  %llu / %llu\n",
                    static_cast<unsigned long long>(item.downloaded),
                    static_cast<unsigned long long>(item.total));
        if (!item.final_path.empty()) std::printf("  file:      %s\n", item.final_path.c_str());
    }
    std::printf("\n  (Ctrl+C exits. Running downloads are owned by their engine process.)\n");
    std::fflush(stdout);
}

bool enable_vt()
{
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(output, &mode)) return false;
    return SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != FALSE;
}

void act_on_selection(const ViewModel& model, int key)
{
    if (model.downloads.empty()) return;
    const auto& item = model.downloads[model.selected];
    if (key == 'c') {
        (void)download::cancel_download(item.id);
    } else if (key == 'r' && item.state != download::JobState::running) {
        // Resume runs the engine in this process until it finishes or pauses.
        download::JobControl control;
        (void)download::resume_download(item.id, control, {});
    }
}

} // namespace

int run_tui(bool once)
{
    const bool vt = enable_vt();

    ViewModel model;
    load(model);
    render(model, vt);
    if (once) return 0;
    if (!vt) {
        std::fprintf(stderr, "this terminal does not support ANSI output\n");
        return 3;
    }

    for (;;) {
        const int key = _getch();
        if (key == 'q' || key == 3 /* Ctrl+C */) break;
        if (key == 0 || key == 224) {
            const int extended = _getch();
            if (extended == 72 && model.selected > 0) --model.selected;      // up
            if (extended == 80 && model.selected + 1 < model.downloads.size()) ++model.selected; // down
        } else if (key == kEnter) {
            model.details = !model.details;
        } else if (key == 'r' || key == 'c') {
            act_on_selection(model, key);
            load(model);
        } else if (key == 'd') {
            load(model);
        }
        render(model, true);
    }
    std::printf("\x1b[?25h\n");
    return 0;
}

} // namespace zeyqen::app
