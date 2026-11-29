// Headless batch runner of gomo-cli (app core layer): executes a command script against a Session
// without FTXUI, waiting deterministically for async engine requests and emitting plain text or
// JSONL lines. No file I/O or FTXUI headers here; main.cpp supplies the script text and stdout.
#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>

#include "core/session.hpp"

namespace gomo::cli {

/// Thread-safe wakeup signal pairing EventQueue's wake callback with runBatch().
class BatchSignal {
  public:
    /// Wakes a waiting batch thread (safe to call from any engine thread).
    void notify();
    /// Waits until notify() was called since the last wait, or until `timeout` elapses.
    void wait(std::chrono::milliseconds timeout);

  private:
    std::mutex              mutex_;
    std::condition_variable cv_;
    bool                    ready_{false};
};

/// Formatting options for runBatch().
struct BatchOptions {
    bool json{false};  ///< Emit one JSON object per line (JSONL) instead of plain text.
};

/// Outcome of a headless batch run.
struct BatchResult {
    int         exitCode{0};     ///< 0 on success, non-zero on parse/session/engine error.
    std::string errorMessage{};  ///< Non-empty when exitCode != 0.
};

/// Runs every non-empty, non-comment (`#`) line of `script` through `session` in order. Waits for
/// async requests (`go`, `analyze`, `cmd --until`) to reach a settled state (`Idle`, `Closed`, or
/// `NoAnswer`) via `waitForEvent` before running the next command. Emits output lines through
/// `emit` (plain text or JSONL) and returns non-zero on the first parse, session, or engine error.
[[nodiscard]] BatchResult runBatch(Session& session, std::string_view script, BatchOptions options,
                                   std::function<void(std::string_view)> emit,
                                   std::function<void()>                 waitForEvent);

}  // namespace gomo::cli
