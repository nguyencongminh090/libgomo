#pragma once

#include <exception>

#define GOMO_HAS_THREADS 0

namespace gomo::detail {

struct Mutex {};

struct UniqueLock {
    explicit UniqueLock(Mutex&) {}
    void lock() {}
    void unlock() {}
};

using LockGuard = UniqueLock;

struct ConditionVariable {
    template <typename Predicate> void wait(UniqueLock&, Predicate ready) {
        // All callbacks run on this thread. A wait can only succeed immediately.
        if (!ready()) std::terminate();
    }
    void notify_all() {}
};

}  // namespace gomo::detail
