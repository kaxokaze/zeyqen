#pragma once

#include <cstdint>

namespace zeyqen::scheduler {

// Hedge decision (M4.4). A hedge is a duplicate read on a slow stream. It is
// allowed only when identity is stable, no other hedge is active, the
// duplicate-byte budget is not exhausted and the slow stream is a real outlier.
struct HedgeSnapshot {
    bool identity_stable = false;
    std::uint32_t active_hedges = 0;
    std::uint64_t duplicate_bytes = 0;
    std::uint64_t duplicate_budget = 0;
    std::uint64_t slowest_stream_tail_ms = 0;
    std::uint64_t median_stream_ms = 0;
};

[[nodiscard]] bool should_hedge(const HedgeSnapshot& snapshot) noexcept;

} // namespace zeyqen::scheduler
