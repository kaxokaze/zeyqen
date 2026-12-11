#include <zeyqen/writer/durability_executor.h>

namespace zeyqen::writer {

DurabilityExecutor::DurabilityExecutor(std::size_t max_queue, unsigned worker_count)
    : max_queue_(max_queue == 0 ? 1 : max_queue)
{
    const unsigned count = worker_count == 0 ? 1 : worker_count;
    workers_.reserve(count);
    for (unsigned i = 0; i < count; ++i) workers_.emplace_back([this] { worker(); });
}

DurabilityExecutor::~DurabilityExecutor()
{
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    work_.notify_all();
    for (std::thread& thread : workers_) {
        if (thread.joinable()) thread.join();
    }
}

bool DurabilityExecutor::submit(std::function<void()> task)
{
    if (!task) return false;
    {
        std::lock_guard lock(mutex_);
        if (stopping_) return false;
        if (queue_.size() >= max_queue_) return false;
        queue_.push_back(std::move(task));
    }
    work_.notify_one();
    return true;
}

void DurabilityExecutor::drain()
{
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return queue_.empty() && active_ == 0; });
}

std::size_t DurabilityExecutor::pending() const
{
    std::lock_guard lock(mutex_);
    return queue_.size();
}

void DurabilityExecutor::worker()
{
    for (;;) {
        std::function<void()> task;
        {
            std::unique_lock lock(mutex_);
            work_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_ && queue_.empty()) return;
            task = std::move(queue_.front());
            queue_.pop_front();
            ++active_;
        }

        task();

        {
            std::lock_guard lock(mutex_);
            --active_;
            if (queue_.empty() && active_ == 0) idle_.notify_all();
        }
    }
}

} // namespace zeyqen::writer
