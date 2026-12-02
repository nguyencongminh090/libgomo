#pragma once

#include <chrono>
#include <cstdint>
#include <functional>

namespace gomo {

/// Runs a task once after a delay. DeadlineEngine uses it for its two timers (ADR-06), so the host
/// decides what a timer is: a thread, a browser `setTimeout`, or a test clock.
///
/// Implementations must be callable from any thread and from inside a task. A task is never run
/// inside `schedule`. The scheduler must outlive every object that scheduled on it.
class Scheduler {
  public:
    /// A unit of work to run later.
    using Task = std::function<void()>;
    /// Names one scheduled timer; never 0.
    using TimerId = std::uint64_t;
    /// A point on the scheduler's clock.
    using TimePoint = std::chrono::steady_clock::time_point;

    virtual ~Scheduler() = default;

    /// Runs `task` once, no earlier than `delay` from now, and returns its id (never 0).
    /// A task of one scheduler may run concurrently with another task of the same scheduler.
    [[nodiscard]] virtual TimerId schedule(std::chrono::milliseconds delay, Task task) = 0;

    /// Cancels a timer. Returns true if its task will now never run; false when it already ran,
    /// is running, or the id is unknown. Does not wait for a running task.
    virtual bool cancel(TimerId id) = 0;

    /// The scheduler's current time, on the clock its delays are measured against.
    [[nodiscard]] virtual TimePoint now() const = 0;
};

}  // namespace gomo
