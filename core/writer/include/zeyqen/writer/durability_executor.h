#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace zeyqen::writer {

// Bounded worker pool for synchronous durability work: FlushFileBuffers,
// journal append and journal flush. Tasks must not mutate download state;
// they publish results that the control executor consumes.
//
// One download has at most one active durability transaction; ordering inside
// a transaction is the task's own responsibility (flush data, then journal).
class DurabilityExecutor {
public:
    explicit DurabilityExecutor(std::size_t max_queue = 64, unsigned worker_count = 2);
    ~DurabilityExecutor();

    DurabilityExecutor(const DurabilityExecutor&) = delete;
    DurabilityExecutor& operator=(const DurabilityExecutor&) = delete;

    // Returns false when the queue is full; the caller applies backpressure.
    [[nodiscard]] bool submit(std::function<void()> task);

    // Blocks until every submitted task has finished.
    void drain();

    [[nodiscard]] std::size_t pending() const;

private:
    void worker();

    mutable std::mutex mutex_;
    std::condition_variable work_;
    std::condition_variable idle_;
    std::deque<std::function<void()>> queue_;
    std::vector<std::thread> workers_;
    std::size_t max_queue_ = 0;
    std::size_t active_ = 0;
    bool stopping_ = false;
};

} // namespace zeyqen::writer
