// M4.2 / M4.3 / M4.4: scheduler decisions, fenced split property test and
// hedge policy.

#include <algorithm>
#include <cstdint>

#include <zeyqen/scheduler/hedge_policy.h>
#include <zeyqen/scheduler/scheduler.h>
#include <zeyqen/scheduler/split_coordinator.h>

#include "test_harness.h"

namespace {

using namespace zeyqen::scheduler;

void test_scheduler()
{
    const Limits limits;

    DownloadSnapshot snapshot;
    CHECK(decide(snapshot, limits).action == ScheduleDecision::Action::hold);

    snapshot.pending_blocks = 10;
    auto decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::open_stream);
    CHECK(decision.target_streams == 1);

    snapshot.active_streams = 3;
    snapshot.origin_active_streams = 3;
    snapshot.global_active_streams = 3;
    snapshot.recent_bytes_per_second = 1000;
    snapshot.pending_blocks = 100;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::open_stream);
    CHECK(decision.target_streams == 4); // ramping below 8

    snapshot.active_streams = 8;
    snapshot.origin_active_streams = 8;
    snapshot.global_active_streams = 8;
    snapshot.pending_blocks = 100;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::open_stream); // above ramp, sustained work

    snapshot.origin_active_streams = limits.per_origin_max;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::hold);

    snapshot.origin_active_streams = 8;
    snapshot.global_active_streams = limits.global_max;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::hold);

    snapshot.global_active_streams = 8;
    snapshot.disk_pressure = true;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::close_stream);
    CHECK(decision.target_streams == 4);

    snapshot.disk_pressure = false;
    snapshot.active_streams = 1;
    snapshot.server_refused = true;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::hold); // minimum one stream

    snapshot.server_refused = false;
    snapshot.active_streams = 5;
    snapshot.recent_failures = 1;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::close_stream);
    CHECK(decision.target_streams == 4);

    snapshot.recent_failures = 0;
    snapshot.consecutive_stalls = 2;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::close_stream);

    snapshot.consecutive_stalls = 0;
    snapshot.active_streams = 10;
    snapshot.pending_blocks = 10;
    decision = decide(snapshot, limits);
    CHECK(decision.action == ScheduleDecision::Action::hold); // no queued blocks
}

void test_hedge()
{
    HedgeSnapshot hedge;
    CHECK(!should_hedge(hedge)); // identity unknown

    hedge.identity_stable = true;
    hedge.duplicate_budget = 1 << 20;
    hedge.median_stream_ms = 500;
    hedge.slowest_stream_tail_ms = 400;
    CHECK(!should_hedge(hedge)); // not an outlier

    hedge.slowest_stream_tail_ms = 1200;
    CHECK(should_hedge(hedge));

    hedge.active_hedges = 1;
    CHECK(!should_hedge(hedge)); // only one hedge

    hedge.active_hedges = 0;
    hedge.duplicate_bytes = hedge.duplicate_budget;
    CHECK(!should_hedge(hedge)); // budget exhausted

    hedge.duplicate_bytes = 0;
    hedge.slowest_stream_tail_ms = 900; // below one second floor
    hedge.median_stream_ms = 400;
    CHECK(!should_hedge(hedge));
}

void test_split_property()
{
    constexpr std::uint64_t kSize = 1ull << 40;
    SplitCoordinator coordinator(0, kSize);

    zeyqen::test::Random random(0xA2A2);
    std::uint32_t reads_outstanding = 0;
    std::uint32_t writes_outstanding = 0;
    std::uint64_t model_write_end = 0;
    bool split_requested = false;
    bool transferred = false;

    for (int event = 0; event < 1000000; ++event) {
        switch (random.below(5)) {
        case 0: {
            const std::uint64_t bytes = random.below(1 << 20);
            const bool accepted = coordinator.on_read_issued(bytes);
            CHECK(accepted == !split_requested);
            if (accepted) ++reads_outstanding;
            break;
        }
        case 1:
            if (reads_outstanding > 0) {
                coordinator.on_read_completed(random.below(1 << 20));
                --reads_outstanding;
            }
            break;
        case 2: {
            const std::uint64_t offset =
                std::min(coordinator.cursor() + random.below(1 << 20), kSize - 1);
            const std::uint64_t bytes = random.below(static_cast<std::uint32_t>(
                std::min<std::uint64_t>(1 << 16, kSize - offset)));
            const bool accepted = coordinator.on_write_issued(offset, bytes);
            CHECK(accepted == !split_requested);
            if (accepted) {
                ++writes_outstanding;
                model_write_end = std::max(model_write_end, offset + bytes);
                CHECK(coordinator.issued_write_end() == model_write_end);
                CHECK(coordinator.issued_write_end() <= kSize);
            }
            break;
        }
        case 3:
            if (writes_outstanding > 0) {
                coordinator.on_write_completed(0, 0);
                --writes_outstanding;
            }
            break;
        case 4:
            if (!split_requested && random.below(1000) == 0) {
                split_requested = coordinator.request_split();
                CHECK(split_requested);
            }
            break;
        }

        const SplitCoordinator::Decision decision = coordinator.poll();
        if (decision.suffix) {
            CHECK(!transferred);
            transferred = true;
            CHECK(reads_outstanding == 0);
            CHECK(writes_outstanding == 0);
            CHECK(decision.suffix->lo == model_write_end);
            CHECK(decision.suffix->hi == kSize);
            // Ownership is a partition: old [0, frozen), new [frozen, end).
            CHECK(decision.suffix->lo <= decision.suffix->hi);
            // After transfer the old owner accepts nothing.
            CHECK(!coordinator.on_read_issued(1));
            CHECK(!coordinator.on_write_issued(0, 1));
        }
    }
    CHECK(transferred);
}

} // namespace

int main()
{
    test_scheduler();
    test_hedge();
    test_split_property();
    return zeyqen::test::failures == 0 ? 0 : 1;
}
