#pragma once

#include <cstdint>
#include <vector>

namespace zeyqen::common {

// Sorted, disjoint, non-adjacent set of half-open byte intervals [begin, end).
// Used for written-byte tracking and block coverage.
class IntervalSet {
public:
    struct Range {
        std::uint64_t begin = 0;
        std::uint64_t end = 0;
    };

    void add(std::uint64_t begin, std::uint64_t end);
    [[nodiscard]] bool contains(std::uint64_t begin, std::uint64_t end) const noexcept;
    [[nodiscard]] std::uint64_t covered() const noexcept;
    // First offset in [0, limit) not covered, or limit when fully covered.
    [[nodiscard]] std::uint64_t first_missing(std::uint64_t limit) const noexcept;
    [[nodiscard]] const std::vector<Range>& ranges() const noexcept { return ranges_; }
    [[nodiscard]] bool empty() const noexcept { return ranges_.empty(); }
    void clear() noexcept { ranges_.clear(); }

private:
    std::vector<Range> ranges_;
};

} // namespace zeyqen::common
