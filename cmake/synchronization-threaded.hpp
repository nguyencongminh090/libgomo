#pragma once

#include <condition_variable>
#include <mutex>

#define GOMO_HAS_THREADS 1

namespace gomo::detail {

using Mutex             = std::mutex;
using LockGuard         = std::lock_guard<Mutex>;
using UniqueLock        = std::unique_lock<Mutex>;
using ConditionVariable = std::condition_variable;

}  // namespace gomo::detail
