// Raw-log Transport decorator (wiring layer, planning gomo-cli F3 and thread model rule 4).
// It sits between the real transport and the protocol adapter and records every line in both
// directions on the EventQueue, so the console sees each line even when the adapter drops it
// (GomocupEngine ignores lines outside a search). Protocol-neutral: the parser is injected.
//
// Threads and locks:
//  - writeLine runs on the UI, reader (a force-queued command) and watchdog (YXSTOP) threads.
//    One write lock is held across "push the >> line" and the inner write, so the >> order on
//    the queue is the wire order. The lock order is: write lock -> queue lock (leaf, released
//    before the inner write) -> inner transport's write lock. Neither StreamTransport nor
//    ProcessTransport calls a listener from writeLine, so nothing re-enters the write lock.
//  - onLine / onClosed run on the inner transport's reader thread (onClosed may run on the
//    thread that calls close()). They hold no decorator lock while they push and forward, so a
//    listener that writes from inside onLine takes the write lock without a cycle.
//  - wake runs inside push, so it may run under the write lock: it must only post. FTXUI
//    PostEvent takes its task-queue mutex only to push, and the loop pops under that mutex
//    and runs the task after releasing it (v7.0.3 task_queue.cpp), so it is a leaf as well.
//    Full order: adapter / DeadlineEngine locks -> write lock -> queue lock (released) ->
//    FTXUI post lock or inner write lock. Nothing takes the write lock while holding either.
#pragma once

#include <atomic>
#include <expected>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>

#include "core/event_queue.hpp"
#include "gomo/parse/line_parser.hpp"
#include "gomo/transport/transport.hpp"

namespace gomo::cli {

/// Records every line sent and received on an EventQueue, then passes it on unchanged.
class RawLogTransport final : public Transport, private TransportListener {
  public:
    /// Reads the inner transport's exit status; called inside onClosed, where it is valid.
    using ExitStatus = std::function<std::optional<int>()>;

    /// Wraps `inner` (not owned; must outlive this). Every item is stamped with `generation`.
    /// `parser` classifies received lines (an empty one makes them Unparsed); `exitStatus`
    /// fills Closed (an empty one leaves it unknown). `queue` must outlive this. Destroy it
    /// only after the inner transport has delivered onClosed (close() it first, planning
    /// "Teardown"), since the reader thread calls into it until then.
    RawLogTransport(Transport& inner, EventQueue& queue, Generation generation,
                    parse::LineParser parser, ExitStatus exitStatus = {});

    RawLogTransport(const RawLogTransport&)            = delete;
    RawLogTransport& operator=(const RawLogTransport&) = delete;

    /// Starts the inner transport with this decorator as its listener; lines go on to
    /// `listener` after they are recorded. Fails like the inner start().
    [[nodiscard]] std::expected<void, TransportError> start(TransportListener& listener) override;

    /// Records the line as Sent, then writes it, both under one lock. Any thread. A line the
    /// inner transport refuses is still recorded (it was attempted); the error is returned.
    [[nodiscard]] std::expected<void, TransportError> writeLine(std::string_view line) override;

    /// Records each line as Sent, then forwards them to the inner writeLines as one unit, all under
    /// one lock. Recorded even when the inner transport refuses them.
    [[nodiscard]] std::expected<void, TransportError> writeLines(
        std::span<const std::string_view> lines) override;

    /// Closes the inner transport; its onClosed is recorded and forwarded as usual.
    void close() override;

  private:
    void onLine(std::string_view line) override;
    void onClosed(CloseReason reason) override;

    Transport&                      inner_;
    EventQueue&                     queue_;
    Generation                      generation_;
    parse::LineParser               parser_;  // reader thread only
    ExitStatus                      exitStatus_;
    std::atomic<TransportListener*> listener_{nullptr};
    std::atomic<bool>               closedForwarded_{false};
    std::mutex                      writeMutex_;  // keeps >> records in wire order
};

}  // namespace gomo::cli
