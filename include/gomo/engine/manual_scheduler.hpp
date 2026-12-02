#pragma once

#include <algorithm>
#include <map>
#include <utility>

#include "gomo/engine/scheduler.hpp"

namespace gomo {

/// A Scheduler whose clock the caller moves, for deterministic tests. Single-threaded: call it
/// from one thread only. Tasks run inside advance(), on the caller's thread.
class ManualScheduler final : public Scheduler {
  public:
    /// Queues `task` to run when the clock reaches now() + `delay`.
    [[nodiscard]] TimerId schedule(std::chrono::milliseconds delay, Task task) override {
        const TimerId id = ++lastId_;
        pending_.emplace(id, Entry{now_ + delay, std::move(task)});
        return id;
    }

    /// Removes a timer that has not run.
    bool cancel(TimerId id) override { return pending_.erase(id) > 0; }

    /// The manual clock; starts at the clock's epoch and moves only in advance().
    [[nodiscard]] TimePoint now() const override { return now_; }

    /// Moves the clock forward by `by`, running every task that falls due, earliest first (ties
    /// in schedule order). A task may schedule or cancel others; one that falls due within the
    /// span runs too, at its own due time.
    void advance(std::chrono::milliseconds by) {
        const TimePoint target = now_ + by;
        for (;;) {
            auto next = pending_.end();
            for (auto it = pending_.begin(); it != pending_.end(); ++it) {
                if (it->second.at > target) continue;
                if (next == pending_.end() || it->second.at < next->second.at) next = it;
            }
            if (next == pending_.end()) break;
            now_      = std::max(now_, next->second.at);
            Task task = std::move(next->second.task);
            pending_.erase(next);
            task();
        }
        now_ = target;
    }

    /// Number of timers waiting to run.
    [[nodiscard]] std::size_t pending() const { return pending_.size(); }

  private:
    struct Entry {
        TimePoint at;
        Task      task;
    };

    TimePoint                now_{};
    TimerId                  lastId_{0};
    std::map<TimerId, Entry> pending_;
};

}  // namespace gomo
