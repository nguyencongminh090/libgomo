#include "gomo/engine/thread_scheduler.hpp"

#include <utility>

namespace gomo {

ThreadScheduler::ThreadScheduler() : timer_([this] { loop(); }) {}

ThreadScheduler::~ThreadScheduler() {
    {
        std::lock_guard lock(mutex_);
        quit_ = true;
    }
    cv_.notify_all();
    timer_.join();  // after this nothing adds to running_
    for (auto& [id, thread] : running_) thread.join();
}

Scheduler::TimerId ThreadScheduler::schedule(std::chrono::milliseconds delay, Task task) {
    std::lock_guard lock(mutex_);
    const TimerId   id = ++lastId_;
    pending_.emplace(now() + delay, Entry{id, std::move(task)});
    cv_.notify_all();
    return id;
}

bool ThreadScheduler::cancel(TimerId id) {
    std::lock_guard lock(mutex_);
    for (auto it = pending_.begin(); it != pending_.end(); ++it) {
        if (it->second.id == id) {
            pending_.erase(it);
            return true;
        }
    }
    return false;
}

Scheduler::TimePoint ThreadScheduler::now() const { return std::chrono::steady_clock::now(); }

// The timer thread only starts tasks and reaps the ones that ended; it never runs a task itself.
void ThreadScheduler::loop() {
    std::unique_lock lock(mutex_);
    while (!quit_) {
        if (!finished_.empty()) {
            std::vector<std::thread> done;
            for (const TimerId id : finished_) {
                done.push_back(std::move(running_.at(id)));
                running_.erase(id);
            }
            finished_.clear();
            lock.unlock();
            for (auto& thread : done) thread.join();
            lock.lock();
            continue;
        }
        if (pending_.empty()) {
            cv_.wait(lock);
            continue;
        }
        const auto at = pending_.begin()->first;
        if (now() < at) {
            cv_.wait_until(lock, at);
            continue;
        }
        Entry entry = std::move(pending_.begin()->second);
        pending_.erase(pending_.begin());
        const TimerId id = entry.id;
        running_.emplace(id, std::thread([this, id, task = std::move(entry.task)] {
                             task();
                             std::lock_guard guard(mutex_);
                             finished_.push_back(id);
                             cv_.notify_all();
                         }));
    }
}

}  // namespace gomo
