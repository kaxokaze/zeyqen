#include <zeyqen/planner/planner.h>

#include <algorithm>

namespace zeyqen::planner {

DownloadPlan make_plan(ResourceSize size, const PlanConfig& config, PlanError& error) noexcept
{
    error = PlanError::none;
    DownloadPlan plan;

    if (config.block_size == 0 || config.max_blocks == 0) {
        error = PlanError::invalid_config;
        return plan;
    }

    if (!size.known) {
        plan.sequential = true;
        return plan;
    }

    plan.total_size = size.total_size;
    if (size.total_size == 0) return plan;

    const std::uint64_t max_blocks = config.max_blocks;
    std::uint64_t block_size = config.block_size;
    const std::uint64_t needed = (size.total_size + block_size - 1) / block_size;
    if (needed > max_blocks) {
        block_size = (size.total_size + max_blocks - 1) / max_blocks;
    }

    std::uint64_t lo = 0;
    std::uint32_t index = 0;
    while (lo < size.total_size) {
        const std::uint64_t hi = std::min(size.total_size, lo + block_size);
        plan.blocks.push_back(Block{index++, lo, hi});
        lo = hi;
    }
    return plan;
}

} // namespace zeyqen::planner
