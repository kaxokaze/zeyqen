// M2: interval set, volume probe, positional writer, durability executor and
// no-overwrite placement.

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <zeyqen/common/interval_set.h>
#include <zeyqen/platform/completion_port.h>
#include <zeyqen/storage/placement.h>
#include <zeyqen/storage/volume_probe.h>
#include <zeyqen/writer/durability_executor.h>
#include <zeyqen/writer/positional_writer.h>

#include "test_harness.h"

namespace {

class TempDirectory {
public:
    TempDirectory()
    {
        wchar_t base[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, base);
        static std::atomic<unsigned> counter{0};
        path_ = std::wstring(base) + L"zeyqen-test-" +
                std::to_wstring(GetCurrentProcessId()) + L"-" +
                std::to_wstring(counter.fetch_add(1));
        CreateDirectoryW(path_.c_str(), nullptr);
    }

    ~TempDirectory()
    {
        WIN32_FIND_DATAW data{};
        const std::wstring pattern = path_ + L"\\*";
        HANDLE find = FindFirstFileW(pattern.c_str(), &data);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                DeleteFileW((path_ + L"\\" + data.cFileName).c_str());
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
        RemoveDirectoryW(path_.c_str());
    }

    [[nodiscard]] const std::wstring& path() const { return path_; }
    [[nodiscard]] std::wstring file(const std::wstring& name) const { return path_ + L"\\" + name; }

private:
    std::wstring path_;
};

std::vector<std::byte> bytes_of(std::string_view text)
{
    std::vector<std::byte> out(text.size());
    std::memcpy(out.data(), text.data(), text.size());
    return out;
}

std::string read_file(const std::wstring& path, std::size_t size)
{
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return {};
    std::string out(size, '\0');
    DWORD read = 0;
    ReadFile(handle, out.data(), static_cast<DWORD>(size), &read, nullptr);
    CloseHandle(handle);
    out.resize(read);
    return out;
}

void test_interval_set()
{
    zeyqen::common::IntervalSet set;
    CHECK(set.first_missing(100) == 0);
    set.add(10, 20);
    set.add(30, 40);
    set.add(15, 35); // bridges both
    CHECK(set.ranges().size() == 1);
    CHECK(set.ranges()[0].begin == 10 && set.ranges()[0].end == 40);
    CHECK(set.covered() == 30);
    CHECK(set.contains(10, 40));
    CHECK(!set.contains(0, 10));
    CHECK(set.first_missing(25) == 0);
    set.add(0, 10);
    CHECK(set.first_missing(25) == 25);
    CHECK(set.first_missing(50) == 40);
    set.add(40, 50);
    CHECK(set.first_missing(50) == 50);
    set.add(5, 5); // empty ignored
    CHECK(set.ranges().size() == 1);
}

void test_volume_probe(const TempDirectory& temp)
{
    zeyqen::storage::VolumeInfo info;
    const DWORD error = zeyqen::storage::probe_volume(temp.path(), info);
    CHECK(error == ERROR_SUCCESS);
    CHECK(!info.filesystem.empty());
    CHECK(!info.mount_point.empty());
    CHECK(info.sector_size > 0);
    CHECK(info.total_bytes > 0);
    CHECK(zeyqen::storage::same_volume(temp.path(), temp.path()));
}

void test_positional_writer(const TempDirectory& temp)
{
    auto port = zeyqen::platform::CompletionPort::create();
    CHECK(port.has_value());
    if (!port) return;

    const std::wstring path = temp.file(L"staging.bin");
    constexpr std::uint64_t kSize = 4096;

    zeyqen::storage::VolumeInfo info;
    const bool sparse_capable =
        zeyqen::storage::probe_volume(temp.path(), info) == ERROR_SUCCESS && info.sparse_supported;

    zeyqen::writer::PositionalWriter writer;
    DWORD error = writer.open(path, *port, sparse_capable, kSize);
    CHECK(error == ERROR_SUCCESS);
    if (error != ERROR_SUCCESS) return;

    const auto first = bytes_of("hello");
    const auto second = bytes_of("world!");
    CHECK(writer.write(100, first) == ERROR_SUCCESS);
    CHECK(writer.write(10, second) == ERROR_SUCCESS);
    CHECK(writer.written().contains(100, 105));
    CHECK(writer.written().contains(10, 16));
    CHECK(writer.written().covered() == 11);

    CHECK(writer.write((std::numeric_limits<std::uint64_t>::max)() - 1, first) ==
          ERROR_ARITHMETIC_OVERFLOW);
    CHECK(writer.poisoned());
    CHECK(writer.write(0, first) == ERROR_ARITHMETIC_OVERFLOW);
    writer.close();

    const std::string content = read_file(path, static_cast<std::size_t>(kSize));
    CHECK(content.size() == kSize);
    CHECK(content.substr(10, 6) == "world!");
    CHECK(content.substr(100, 5) == "hello");
    CHECK(content[0] == '\0');
}

void test_staged_fill(const TempDirectory& temp)
{
    auto port = zeyqen::platform::CompletionPort::create();
    CHECK(port.has_value());
    if (!port) return;

    const std::wstring path = temp.file(L"fill.bin");
    constexpr std::uint64_t kSize = 40ull * 1024 * 1024;

    zeyqen::writer::PositionalWriter writer;
    DWORD error = writer.open(path, *port, false, kSize);
    CHECK(error == ERROR_SUCCESS);
    if (error != ERROR_SUCCESS) return;

    int cancel_checks = 0;
    zeyqen::writer::PositionalWriter::FillControl cancel_control;
    cancel_control.cancelled = [&] { return ++cancel_checks > 2; };
    CHECK(writer.staged_fill(kSize, cancel_control) == ERROR_CANCELLED);
    CHECK(writer.fill_frontier() == 32ull * 1024 * 1024);

    int pause_checks = 0;
    zeyqen::writer::PositionalWriter::FillControl pause_control;
    pause_control.paused = [&] { return pause_checks++ < 2; };
    CHECK(writer.staged_fill(kSize, pause_control) == ERROR_SUCCESS);
    CHECK(writer.fill_frontier() == kSize);
    CHECK(pause_checks >= 2);
    writer.close();
}

void test_durability_executor()
{
    zeyqen::writer::DurabilityExecutor executor(2, 2);
    std::atomic<bool> release{false};
    std::atomic<int> started{0};
    std::atomic<int> ran{0};
    const auto caller = std::this_thread::get_id();
    std::atomic<bool> off_caller{false};

    const auto blocking = [&] {
        if (std::this_thread::get_id() != caller) off_caller = true;
        started.fetch_add(1);
        while (!release.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        ran.fetch_add(1);
    };

    CHECK(executor.submit(blocking));
    CHECK(executor.submit(blocking));
    while (started.load() < 2) std::this_thread::sleep_for(std::chrono::milliseconds(1));

    CHECK(executor.submit(blocking));
    CHECK(executor.submit(blocking));
    CHECK(!executor.submit(blocking)); // queue full: both workers busy, two queued

    release = true;
    executor.drain();
    CHECK(ran.load() == 4);
    CHECK(off_caller.load());
    CHECK(executor.pending() == 0);
}

void test_placement(const TempDirectory& temp)
{
    const std::wstring existing = temp.file(L"file.bin");
    HANDLE handle = CreateFileW(existing.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(handle != INVALID_HANDLE_VALUE);
    if (handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(handle, "original", 8, &written, nullptr);
        CloseHandle(handle);
    }

    const std::wstring staging = temp.file(L"staging.tmp");
    handle = CreateFileW(staging.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(handle != INVALID_HANDLE_VALUE);
    if (handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(handle, "new-data", 8, &written, nullptr);
        CloseHandle(handle);
    }

    zeyqen::storage::PlacementResult result;
    CHECK(zeyqen::storage::place_no_overwrite(staging, temp.path(), L"file.bin", result) ==
          ERROR_SUCCESS);
    CHECK(result.final_path == temp.file(L"file (1).bin"));
    CHECK(read_file(existing, 8) == "original");
    CHECK(read_file(result.final_path, 8) == "new-data");

    // Two racers with the same preferred name must never clobber each other.
    const std::wstring a = temp.file(L"race-a.tmp");
    const std::wstring b = temp.file(L"race-b.tmp");
    for (const std::wstring& path : {a, b}) {
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    }
    zeyqen::storage::PlacementResult result_a;
    zeyqen::storage::PlacementResult result_b;
    std::thread thread_a([&] {
        (void)zeyqen::storage::place_no_overwrite(a, temp.path(), L"race.bin", result_a);
    });
    std::thread thread_b([&] {
        (void)zeyqen::storage::place_no_overwrite(b, temp.path(), L"race.bin", result_b);
    });
    thread_a.join();
    thread_b.join();
    CHECK(!result_a.final_path.empty());
    CHECK(!result_b.final_path.empty());
    CHECK(result_a.final_path != result_b.final_path);
}

} // namespace

int main()
{
    const TempDirectory temp;
    test_interval_set();
    test_volume_probe(temp);
    test_positional_writer(temp);
    test_staged_fill(temp);
    test_durability_executor();
    test_placement(temp);
    return zeyqen::test::failures == 0 ? 0 : 1;
}
