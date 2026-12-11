#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <span>
#include <string>

#include <zeyqen/common/interval_set.h>
#include <zeyqen/platform/completion_port.h>
#include <zeyqen/platform/unique_handle.h>

namespace zeyqen::writer {

// One overlapped staging-file handle with positional writes tracked in an
// interval set.
//
// Single-owner model: one write at a time. Any I/O failure poisons the writer:
// the file must be discarded, never trusted.
class PositionalWriter {
public:
    PositionalWriter() noexcept = default;
    ~PositionalWriter() { close(); }

    PositionalWriter(const PositionalWriter&) = delete;
    PositionalWriter& operator=(const PositionalWriter&) = delete;

    // Opens the staging file (creating/truncating unless `truncate` is false),
    // associates it with the port, optionally marks it sparse and extends it
    // to `size` bytes when that is larger than the current end of file.
    [[nodiscard]] DWORD open(const std::wstring& path, zeyqen::platform::CompletionPort& port,
                            bool sparse, std::uint64_t size, bool truncate = true) noexcept;

    // Overlapped positional write, waiting for completion. Writes cannot
    // escape the current owner range; ownership checks live above this layer.
    [[nodiscard]] DWORD write(std::uint64_t offset, std::span<const std::byte> data) noexcept;

    // Synchronous flush. Call only from a durability worker, never from the
    // control executor or an IOCP completion worker.
    [[nodiscard]] DWORD flush() noexcept;

    // Fallback for volumes without sparse-file support: writes zeroes over
    // [0, size) in bounded steps, yielding between steps and honouring pause
    // and cancel. The fill frontier is tracked separately from real writes.
    struct FillControl {
        std::function<bool()> paused;  // true while the fill should hold
        std::function<bool()> cancelled; // true when the fill must stop
    };
    [[nodiscard]] DWORD staged_fill(std::uint64_t size, const FillControl& control) noexcept;

    [[nodiscard]] std::uint64_t fill_frontier() const noexcept { return fill_frontier_; }

    [[nodiscard]] const zeyqen::common::IntervalSet& written() const noexcept { return written_; }
    [[nodiscard]] bool poisoned() const noexcept { return poisoned_; }
    [[nodiscard]] DWORD poison_error() const noexcept { return poison_error_; }
    [[nodiscard]] HANDLE handle() const noexcept { return handle_.get(); }

    void close() noexcept;

private:
    [[nodiscard]] DWORD wait_completion(DWORD& bytes) noexcept;
    [[nodiscard]] DWORD poison(DWORD error) noexcept;

    zeyqen::platform::UniqueHandle handle_;
    zeyqen::platform::CompletionPort* port_ = nullptr;
    OVERLAPPED overlapped_{};
    ULONG_PTR key_ = 0;
    zeyqen::common::IntervalSet written_;
    std::uint64_t fill_frontier_ = 0;
    bool poisoned_ = false;
    DWORD poison_error_ = ERROR_SUCCESS;
};

} // namespace zeyqen::writer
