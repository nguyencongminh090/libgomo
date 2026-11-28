// The one queue between the engine threads and the UI thread (app core layer, planning gomo-cli,
// "Thread model"). Engine threads push; the UI thread drains and owns all session state.
//
// Ordering and locking rule (the boundary contract, planning thread model rules 1-8):
//  1. Session state is owned and changed by the UI thread only. Engine callbacks never touch it.
//  2. The reader and watchdog threads (and a UI-thread write) only push items onto this queue.
//     push() calls the wake callback itself when the push made the queue non-empty.
//  3. The queue mutex is a leaf lock: nothing else is locked while it is held, and no callback
//     (not even wake) runs under it; wake runs after it is released. wake must not block and
//     must not call into the engine or the transport (FTXUI PostEvent only posts).
//  4. Order is push order across all producers. The raw-log decorator pushes a received line
//     before forwarding it to the adapter (the line precedes its events), a sent line before the
//     inner write (`>> YXSTOP` precedes the move it causes), and Closed before forwarding
//     onClosed (the close precedes the adapter's "connection closed" errors).
//  5. The UI drains the whole queue on each wake and on each frame, then renders once.
//  6. Wake is edge-triggered: only a push into an empty queue wakes. Every item is therefore
//     followed by a wake that comes after it, or sits behind an item whose wake is still due,
//     so a UI that drains everything on each wake never misses an item.
//  7. Generation: each engine stack gets its number when it is built (nextGeneration()), and
//     every producer of that stack stamps that fixed number on all its items. drain() returns
//     only items of the current generation, so after `engine restart` a late line, event or
//     close of the old stack is dropped, whenever it arrives.
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "gomo/core/search_event.hpp"
#include "gomo/transport/transport.hpp"

namespace gomo::cli {

/// Numbers an engine stack; items of an older stack are dropped at drain.
using Generation = std::uint64_t;

/// Which way a raw line went on the wire.
enum class LineDirection {
    Sent,      ///< Written to the engine (console `>>`).
    Received,  ///< Read from the engine (console `<<`).
};

/// What a raw line is, for the console colour and filters (F3).
enum class LineKind {
    Sent,      ///< A line written to the engine; sent lines are not parsed.
    Info,      ///< InfoEvent.
    BestMove,  ///< A search result: BestMoveEvent, SwapEvent, PassEvent or ResignEvent.
    Message,   ///< MessageEvent.
    Error,     ///< ErrorEvent.
    Unparsed,  ///< UnparsedEvent, or no parser was given.
    Custom,    ///< CustomEvent from an application parser.
};

/// Maps a parsed received line to its console kind.
[[nodiscard]] LineKind lineKind(const SearchEvent& event) noexcept;

/// An event an engine request sink received, tagged with its request.
struct EngineEvent {
    Generation    generation{};  ///< The engine stack that produced it.
    std::uint64_t requestId{};   ///< The session's id of the request whose sink got it.
    SearchEvent   event{};       ///< The event itself.
    /// True when this event ended its request: a terminal event, or the event an Until
    /// predicate accepted (that one need not be terminal). Set by RequestSink (CLI-05).
    bool last{false};
};

/// One line as it crossed the wire, for the engine console.
struct RawLine {
    Generation    generation{};  ///< The engine stack that produced it.
    LineDirection direction{};   ///< Sent or received.
    std::string   text{};        ///< The line without its terminator.
    LineKind      kind{};        ///< LineKind::Sent for a sent line, else the parsed kind.
};

/// The transport of an engine stack ended.
struct Closed {
    Generation         generation{};  ///< The engine stack that produced it.
    CloseReason        reason{};      ///< Why the transport ended.
    std::optional<int> exitStatus{};  ///< Exit code, -N for signal N; empty if unknown.
};

/// Everything the UI thread receives from the engine threads.
using QueueItem = std::variant<EngineEvent, RawLine, Closed>;

/// Returns the generation an item was stamped with.
[[nodiscard]] Generation generationOf(const QueueItem& item) noexcept;

/// Mutex-protected FIFO from the engine threads to the UI thread (see the rule at the top of
/// this file). push() is safe from any thread; drain() and nextGeneration() belong to the UI
/// thread.
class EventQueue {
  public:
    /// Called after a push made the queue non-empty, outside the lock. Must not block.
    using Wake = std::function<void()>;

    /// Starts at generation 0 with an empty queue. An empty `wake` is never called.
    explicit EventQueue(Wake wake = {});

    EventQueue(const EventQueue&)            = delete;
    EventQueue& operator=(const EventQueue&) = delete;

    /// Appends an item, then calls wake if the queue was empty. Any thread; never blocks
    /// beyond the leaf lock. The wake callback may push or drain (it runs unlocked).
    void push(QueueItem item);

    /// Takes every queued item in push order and returns those of the current generation;
    /// older items are discarded. UI thread.
    [[nodiscard]] std::vector<QueueItem> drain();

    /// Starts a new engine stack: increments the generation and returns it. Call it before
    /// building the new stack, after the old transport is closed. UI thread.
    Generation nextGeneration();

    /// Returns the current generation.
    [[nodiscard]] Generation generation() const;

  private:
    Wake                   wake_;
    mutable std::mutex     mutex_;
    std::vector<QueueItem> items_;          // guarded by mutex_
    Generation             generation_{0};  // guarded by mutex_
};

}  // namespace gomo::cli
