#pragma once

#include <cstdint>
#include <vector>

namespace zeyqen::planner {

// Half-open byte block [lo, hi).
struct Block {
    std::uint32_t index = 0;
    std::uint64_t lo = 0;
    std::uint64_t hi = 0;
};

struct PlanConfig {
    std::uint32_t block_size = 1024 * 1024;
    std::uint32_t max_blocks = 4096;
};

struct ResourceSize {
    std::uint64_t total_size = 0;
    bool known = false;
};

enum class PlanError {
    none,
    invalid_config,
};

struct DownloadPlan {
    bool sequential = false; // unknown size: one open-ended stream
    std::uint64_t total_size = 0;
    std::vector<Block> blocks;
};

// Deterministic and pure. Unknown size yields sequential mode. Known size is
// split into contiguous half-open blocks covering [0, total_size) exactly once;
// the block size grows automatically when the configured size would exceed
// max_blocks.
[[nodiscard]] DownloadPlan make_plan(ResourceSize size, const PlanConfig& config,
                                    PlanError& error) noexcept;

} // namespace zeyqen::planner
