#pragma once

#include <cstdint>
#include <optional>

namespace zeyqen::scheduler {

// Fenced split protocol (amendment A2).
//
// A split is not made at a "safe zone" guessed from a lagging cursor. The old
// stream stops reading, its read completions drain, every write it already
// issued completes, and only then is the issued write end frozen. Ownership of
// [frozen, end) transfers to a new stream; the old stream keeps [start, frozen).
class SplitCoordinator {
public:
    struct Range {
        std::uint64_t lo = 0;
        std::uint64_t hi = 0;
    };

    enum class State {
        running,
        split_pending,
        drained,
        transferred,
    };

    struct Decision {
        State state = State::running;
        std::optional<Range> suffix;
    };

    SplitCoordinator(std::uint64_t start, std::uint64_t end) noexcept;

    // Stops new reads and writes from being accepted.
    bool request_split() noexcept;
    // Returns false when the read is rejected (split pending).
    bool on_read_issued(std::uint64_t bytes) noexcept;
    void on_read_completed(std::uint64_t bytes) noexcept;
    // Returns false when the write is rejected (split pending).
    bool on_write_issued(std::uint64_t offset, std::uint64_t bytes) noexcept;
    void on_write_completed(std::uint64_t offset, std::uint64_t bytes) noexcept;

    // Call after events; when drained it returns the transferred suffix once.
    Decision poll() noexcept;

    [[nodiscard]] State state() const noexcept { return state_; }
    [[nodiscard]] std::uint64_t cursor() const noexcept { return cursor_; }
    [[nodiscard]] std::uint64_t issued_write_end() const noexcept { return issued_write_end_; }
    [[nodiscard]] std::uint32_t reads_in_flight() const noexcept { return reads_in_flight_; }
    [[nodiscard]] std::uint32_t writes_in_flight() const noexcept { return writes_in_flight_; }

private:
    std::uint64_t start_ = 0;
    std::uint64_t end_ = 0;
    std::uint64_t cursor_ = 0;
    std::uint64_t issued_write_end_ = 0;
    std::uint32_t reads_in_flight_ = 0;
    std::uint32_t writes_in_flight_ = 0;
    State state_ = State::running;
};

} // namespace zeyqen::scheduler
