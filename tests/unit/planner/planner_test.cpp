// M4.1: deterministic planner with complete, non-overlapping coverage.

#include <cstdint>

#include <zeyqen/planner/planner.h>

#include "test_harness.h"

namespace {

void check_plan(const zeyqen::planner::DownloadPlan& plan, std::uint64_t size,
                std::uint32_t max_blocks)
{
    CHECK(plan.total_size == size);
    CHECK(plan.blocks.size() <= max_blocks);
    std::uint64_t cursor = 0;
    for (const auto& block : plan.blocks) {
        CHECK(block.lo == cursor);
        CHECK(block.hi > block.lo);
        cursor = block.hi;
    }
    CHECK(cursor == size);
}

} // namespace

int main()
{
    using namespace zeyqen::planner;

    PlanError error = PlanError::none;
    const DownloadPlan unknown = make_plan(ResourceSize{0, false}, PlanConfig{}, error);
    CHECK(error == PlanError::none);
    CHECK(unknown.sequential);
    CHECK(unknown.blocks.empty());

    const DownloadPlan empty = make_plan(ResourceSize{0, true}, PlanConfig{}, error);
    CHECK(error == PlanError::none);
    CHECK(!empty.sequential);
    CHECK(empty.blocks.empty());

    {
        PlanConfig config;
        config.block_size = 1024;
        config.max_blocks = 100;
        const DownloadPlan plan = make_plan(ResourceSize{10 * 1024, true}, config, error);
        CHECK(error == PlanError::none);
        CHECK(plan.blocks.size() == 10);
        check_plan(plan, 10 * 1024, 100);
    }

    {
        // Auto-scaling keeps the block count bounded.
        PlanConfig config;
        config.block_size = 4096;
        config.max_blocks = 1024;
        const std::uint64_t size = 1024ull * 1024 * 1024; // 1 GiB
        const DownloadPlan plan = make_plan(ResourceSize{size, true}, config, error);
        CHECK(error == PlanError::none);
        check_plan(plan, size, 1024);
    }

    {
        PlanConfig config;
        config.block_size = 0;
        const DownloadPlan plan = make_plan(ResourceSize{100, true}, config, error);
        CHECK(error == PlanError::invalid_config);
        CHECK(plan.blocks.empty());
    }

    // Property loop: coverage, no overlap, bound and determinism.
    zeyqen::test::Random random(0xC0FFEE);
    for (int iteration = 0; iteration < 2000; ++iteration) {
        PlanConfig config;
        config.block_size = 1 + random.below(1 << 20);
        config.max_blocks = 1 + random.below(4096);
        const std::uint64_t size = random.next64() % (4ull * 1024 * 1024 * 1024);
        const DownloadPlan plan = make_plan(ResourceSize{size, true}, config, error);
        CHECK(error == PlanError::none);
        check_plan(plan, size, config.max_blocks);

        const DownloadPlan again = make_plan(ResourceSize{size, true}, config, error);
        CHECK(again.blocks.size() == plan.blocks.size());
        for (std::size_t i = 0; i < plan.blocks.size(); ++i) {
            CHECK(again.blocks[i].lo == plan.blocks[i].lo);
            CHECK(again.blocks[i].hi == plan.blocks[i].hi);
        }
    }

    return zeyqen::test::failures == 0 ? 0 : 1;
}
