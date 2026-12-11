#pragma once

#include <cstdint>

namespace zeyqen::scheduler {

struct Limits {
    std::uint32_t global_max = 32;
    std::uint32_t per_origin_max = 16;
    std::uint32_t initial_ramp = 8;
};

// Immutable observation used by the pure decision function.
struct DownloadSnapshot {
    std::uint32_t active_streams = 0;
    std::uint32_t pending_blocks = 0;
    std::uint32_t origin_active_streams = 0;
    std::uint32_t global_active_streams = 0;
    std::uint64_t recent_bytes_per_second = 0;
    std::uint32_t recent_failures = 0;
    std::uint32_t consecutive_stalls = 0;
    bool disk_pressure = false;
    bool server_refused = false;
};

struct ScheduleDecision {
    enum class Action {
        hold,
        open_stream,
        close_stream,
    };
    Action action = Action::hold;
    std::uint32_t target_streams = 0;
    const char* reason = "";
};

// Pure: no allocation, no Win32, no clock. The caller applies the decision and
// feeds the resulting snapshot back in.
[[nodiscard]] ScheduleDecision decide(const DownloadSnapshot& snapshot,
                                      const Limits& limits) noexcept;

} // namespace zeyqen::scheduler
