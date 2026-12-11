#include <zeyqen/common/interval_set.h>

#include <algorithm>

namespace zeyqen::common {

void IntervalSet::add(std::uint64_t begin, std::uint64_t end)
{
    if (begin >= end) return;

    Range incoming{begin, end};

    // Insert before the first range that starts after the incoming end,
    // then merge every overlapping or adjacent range.
    auto position = std::lower_bound(
        ranges_.begin(), ranges_.end(), incoming.begin,
        [](const Range& range, std::uint64_t value) { return range.end < value; });

    auto merge_end = position;
    while (merge_end != ranges_.end() && merge_end->begin <= incoming.end) {
        incoming.begin = std::min(incoming.begin, merge_end->begin);
        incoming.end = std::max(incoming.end, merge_end->end);
        ++merge_end;
    }
    const auto insert_at = ranges_.erase(position, merge_end);
    ranges_.insert(insert_at, incoming);
}

bool IntervalSet::contains(std::uint64_t begin, std::uint64_t end) const noexcept
{
    if (begin >= end) return true;
    for (const Range& range : ranges_) {
        if (range.begin <= begin && end <= range.end) return true;
        if (range.begin > begin) return false;
    }
    return false;
}

std::uint64_t IntervalSet::covered() const noexcept
{
    std::uint64_t total = 0;
    for (const Range& range : ranges_) total += range.end - range.begin;
    return total;
}

std::uint64_t IntervalSet::first_missing(std::uint64_t limit) const noexcept
{
    std::uint64_t cursor = 0;
    for (const Range& range : ranges_) {
        if (range.begin > cursor) return cursor;
        cursor = std::max(cursor, range.end);
        if (cursor >= limit) return limit;
    }
    return cursor >= limit ? limit : cursor;
}

} // namespace zeyqen::common
