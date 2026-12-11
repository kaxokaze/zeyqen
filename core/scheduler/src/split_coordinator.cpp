#include <zeyqen/scheduler/split_coordinator.h>

namespace zeyqen::scheduler {

SplitCoordinator::SplitCoordinator(std::uint64_t start, std::uint64_t end) noexcept
    : start_(start), end_(end), cursor_(start), issued_write_end_(start)
{
}

bool SplitCoordinator::request_split() noexcept
{
    if (state_ != State::running) return false;
    state_ = State::split_pending;
    return true;
}

bool SplitCoordinator::on_read_issued(std::uint64_t bytes) noexcept
{
    (void)bytes;
    if (state_ != State::running) return false;
    ++reads_in_flight_;
    return true;
}

void SplitCoordinator::on_read_completed(std::uint64_t bytes) noexcept
{
    if (reads_in_flight_ > 0) --reads_in_flight_;
    if (cursor_ + bytes <= end_) cursor_ += bytes;
}

bool SplitCoordinator::on_write_issued(std::uint64_t offset, std::uint64_t bytes) noexcept
{
    if (state_ != State::running) return false;
    if (offset < start_ || offset > end_ || bytes > end_ - offset) return false;
    ++writes_in_flight_;
    if (offset + bytes > issued_write_end_) issued_write_end_ = offset + bytes;
    return true;
}

void SplitCoordinator::on_write_completed(std::uint64_t offset, std::uint64_t bytes) noexcept
{
    (void)offset;
    (void)bytes;
    if (writes_in_flight_ > 0) --writes_in_flight_;
}

SplitCoordinator::Decision SplitCoordinator::poll() noexcept
{
    Decision decision;
    decision.state = state_;
    if (state_ == State::split_pending && reads_in_flight_ == 0 && writes_in_flight_ == 0) {
        state_ = State::transferred;
        decision.state = state_;
        decision.suffix = Range{issued_write_end_, end_};
    }
    return decision;
}

} // namespace zeyqen::scheduler
