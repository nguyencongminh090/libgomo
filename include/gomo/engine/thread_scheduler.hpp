#pragma once

#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include "gomo/engine/scheduler.hpp"

namespace gomo {

/// A Scheduler on real threads: one timer thread, and each task runs on a thread of its own so a
/// task blocked in a stalled engine write cannot hold back a later timer (TRANS-02).
/// The destructor drops timers not yet due and joins the tasks that run.
class ThreadScheduler final : public Scheduler {
  public:
    /// Starts the timer thread.
    ThreadScheduler();
    /// Drops timers not yet due and joins the running tasks.
    ~ThreadScheduler() override;
    ThreadScheduler(const ThreadScheduler&)            = delete;
    ThreadScheduler& operator=(const ThreadScheduler&) = delete;

    /// Queues `task`; it runs on its own thread once due.
    [[nodiscard]] TimerId schedule(std::chrono::milliseconds delay, Task task) override;
    /// Removes a timer that has not started.
    bool cancel(TimerId id) override;
    /// The steady clock.
    [[nodiscard]] TimePoint now() const override;

  private:
    struct Entry {
        TimerId id;
        Task    task;
    };

    void loop();

    mutable std::mutex              mutex_;
    std::condition_variable         cv_;
    std::multimap<TimePoint, Entry> pending_;
    std::map<TimerId, std::thread>  running_;
    std::vector<TimerId>            finished_;  // tasks to join
    TimerId                         lastId_{0};
    bool                            quit_{false};
    std::thread                     timer_;
};

}  // namespace gomo
