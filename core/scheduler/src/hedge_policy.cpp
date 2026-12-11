#include <zeyqen/scheduler/hedge_policy.h>

namespace zeyqen::scheduler {

bool should_hedge(const HedgeSnapshot& snapshot) noexcept
{
    if (!snapshot.identity_stable) return false;
    if (snapshot.active_hedges != 0) return false;
    if (snapshot.duplicate_bytes >= snapshot.duplicate_budget) return false;
    if (snapshot.median_stream_ms == 0) return false;
    // Only a clear outlier: twice the median and at least one second.
    return snapshot.slowest_stream_tail_ms >= snapshot.median_stream_ms * 2 &&
           snapshot.slowest_stream_tail_ms >= 1000;
}

} // namespace zeyqen::scheduler
