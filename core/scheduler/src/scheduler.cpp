#include <zeyqen/scheduler/scheduler.h>

#include <algorithm>

namespace zeyqen::scheduler {

ScheduleDecision decide(const DownloadSnapshot& snapshot, const Limits& limits) noexcept
{
    ScheduleDecision decision;
    decision.target_streams = snapshot.active_streams;

    const auto hold = [&](const char* reason) {
        decision.action = ScheduleDecision::Action::hold;
        decision.reason = reason;
        return decision;
    };
    const auto close = [&](std::uint32_t target, const char* reason) {
        decision.action = ScheduleDecision::Action::close_stream;
        decision.target_streams = target;
        decision.reason = reason;
        return decision;
    };
    const auto open = [&](std::uint32_t target, const char* reason) {
        decision.action = ScheduleDecision::Action::open_stream;
        decision.target_streams = target;
        decision.reason = reason;
        return decision;
    };

    if (snapshot.active_streams == 0) {
        if (snapshot.pending_blocks == 0) return hold("no work");
        if (snapshot.global_active_streams >= limits.global_max) return hold("global cap");
        if (snapshot.origin_active_streams >= limits.per_origin_max) return hold("origin cap");
        return open(1, "start");
    }

    if (snapshot.disk_pressure) {
        if (snapshot.active_streams <= 1) return hold("disk pressure at minimum");
        return close(std::max<std::uint32_t>(1, snapshot.active_streams / 2), "disk pressure");
    }

    if (snapshot.server_refused) {
        if (snapshot.active_streams <= 1) return hold("server refused at minimum");
        return close(snapshot.active_streams - 1, "server refused");
    }

    if (snapshot.recent_failures > 0 || snapshot.consecutive_stalls > 0) {
        if (snapshot.active_streams <= 1) return hold("failures at minimum");
        return close(snapshot.active_streams - 1, "failures or stalls");
    }

    if (snapshot.pending_blocks <= snapshot.active_streams) return hold("no queued blocks");

    const std::uint32_t per_origin_cap =
        std::min(limits.per_origin_max, limits.global_max);
    if (snapshot.origin_active_streams >= per_origin_cap) return hold("origin cap");
    if (snapshot.global_active_streams >= limits.global_max) return hold("global cap");

    if (snapshot.active_streams < limits.initial_ramp) {
        return open(snapshot.active_streams + 1, "ramp");
    }

    // After the ramp, grow only while the origin keeps serving data and there
    // is meaningful queued work.
    if (snapshot.recent_bytes_per_second == 0) return hold("no throughput");
    if (snapshot.pending_blocks >= snapshot.active_streams * 2) {
        return open(snapshot.active_streams + 1, "sustained work");
    }
    return hold("steady");
}

} // namespace zeyqen::scheduler
