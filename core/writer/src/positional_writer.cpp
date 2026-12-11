#include <zeyqen/writer/positional_writer.h>

#include <winioctl.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>

namespace zeyqen::writer {

DWORD PositionalWriter::open(const std::wstring& path,
                             zeyqen::platform::CompletionPort& port, bool sparse,
                             std::uint64_t size, bool truncate) noexcept
{
    close();

    zeyqen::platform::UniqueHandle handle(CreateFileW(
        path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        truncate ? CREATE_ALWAYS : OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr));
    if (!handle.valid()) return GetLastError();

    key_ = reinterpret_cast<ULONG_PTR>(this);
    if (!port.associate(handle.get(), key_)) return GetLastError();

    if (sparse) {
        DWORD returned = 0;
        if (!DeviceIoControl(handle.get(), FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &returned,
                             nullptr)) {
            return GetLastError();
        }
    }

    LARGE_INTEGER current{};
    if (!GetFileSizeEx(handle.get(), &current)) return GetLastError();
    const std::uint64_t target = std::max<std::uint64_t>(size, static_cast<std::uint64_t>(current.QuadPart));
    FILE_END_OF_FILE_INFO end_of_file{};
    end_of_file.EndOfFile.QuadPart = static_cast<LONGLONG>(target);
    if (!SetFileInformationByHandle(handle.get(), FileEndOfFileInfo, &end_of_file,
                                    sizeof(end_of_file))) {
        return GetLastError();
    }

    handle_ = std::move(handle);
    port_ = &port;
    written_.clear();
    poisoned_ = false;
    poison_error_ = ERROR_SUCCESS;
    return ERROR_SUCCESS;
}

DWORD PositionalWriter::write(std::uint64_t offset, std::span<const std::byte> data) noexcept
{
    if (poisoned_) return poison_error_;
    if (!handle_.valid() || port_ == nullptr) return ERROR_INVALID_HANDLE;
    if (data.empty()) return ERROR_SUCCESS;

    constexpr std::size_t kMaxChunk = 1u << 20;
    std::size_t sent = 0;
    while (sent < data.size()) {
        const std::size_t chunk = std::min(kMaxChunk, data.size() - sent);
        if (offset > (std::numeric_limits<std::uint64_t>::max)() - sent) {
            return poison(ERROR_ARITHMETIC_OVERFLOW);
        }
        const std::uint64_t position = offset + sent;
        if (chunk > (std::numeric_limits<std::uint64_t>::max)() - position) {
            return poison(ERROR_ARITHMETIC_OVERFLOW);
        }

        std::memset(&overlapped_, 0, sizeof(overlapped_));
        overlapped_.Offset = static_cast<DWORD>(position & 0xffffffffu);
        overlapped_.OffsetHigh = static_cast<DWORD>(position >> 32);

        if (!WriteFile(handle_.get(), data.data() + sent, static_cast<DWORD>(chunk), nullptr,
                       &overlapped_)) {
            const DWORD error = GetLastError();
            if (error != ERROR_IO_PENDING) return poison(error);
        }

        DWORD bytes = 0;
        const DWORD wait_error = wait_completion(bytes);
        if (wait_error != ERROR_SUCCESS) return poison(wait_error);
        if (bytes == 0) return poison(ERROR_WRITE_FAULT);

        written_.add(position, position + bytes);
        sent += bytes;
    }
    return ERROR_SUCCESS;
}

DWORD PositionalWriter::staged_fill(std::uint64_t size, const FillControl& control) noexcept
{
    constexpr std::uint64_t kStep = 16ull * 1024 * 1024; // 16 MiB maximum step
    constexpr std::size_t kZeroChunk = 1u << 20;

    if (!handle_.valid()) return ERROR_INVALID_HANDLE;

    static const std::vector<std::byte> zeros(kZeroChunk, std::byte{0});
    fill_frontier_ = 0;

    while (fill_frontier_ < size) {
        if (control.cancelled && control.cancelled()) return ERROR_CANCELLED;
        while (control.paused && control.paused()) {
            if (control.cancelled && control.cancelled()) return ERROR_CANCELLED;
            Sleep(50);
        }

        const std::uint64_t step_end = std::min(size, fill_frontier_ + kStep);
        while (fill_frontier_ < step_end) {
            const std::size_t chunk = static_cast<std::size_t>(
                std::min<std::uint64_t>(kZeroChunk, step_end - fill_frontier_));
            const DWORD error = write(fill_frontier_,
                                      std::span<const std::byte>(zeros.data(), chunk));
            if (error != ERROR_SUCCESS) return error;
            fill_frontier_ += chunk;
        }
        // Yield so pause/cancel and other work stay responsive.
        Sleep(0);
    }
    return ERROR_SUCCESS;
}

DWORD PositionalWriter::flush() noexcept
{
    if (!handle_.valid()) return ERROR_INVALID_HANDLE;
    if (!FlushFileBuffers(handle_.get())) return GetLastError();
    return ERROR_SUCCESS;
}

void PositionalWriter::close() noexcept
{
    handle_.reset();
    port_ = nullptr;
}

DWORD PositionalWriter::wait_completion(DWORD& bytes) noexcept
{
    for (;;) {
        const zeyqen::platform::CompletionResult completion = port_->wait();
        if (!completion.dequeued) {
            return completion.error != ERROR_SUCCESS ? completion.error : ERROR_INVALID_HANDLE;
        }
        if (completion.overlapped != &overlapped_ || completion.key != key_) continue;
        bytes = completion.bytes;
        return completion.succeeded ? ERROR_SUCCESS : completion.error;
    }
}

DWORD PositionalWriter::poison(DWORD error) noexcept
{
    poisoned_ = true;
    poison_error_ = error != ERROR_SUCCESS ? error : ERROR_WRITE_FAULT;
    return poison_error_;
}

} // namespace zeyqen::writer
