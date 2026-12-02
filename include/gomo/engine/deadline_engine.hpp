#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "gomo/core/command_port.hpp"
#include "gomo/core/engine_port.hpp"
#include "gomo/detail/synchronization.hpp"
#include "gomo/engine/scheduler.hpp"

namespace gomo {

/// Gives any EnginePort a search deadline. The wrapped engine is not owned and must outlive
/// this object; destroy this object only after the engine has stopped delivering events
/// (close its transport first). If a write to
/// the engine is blocked (full stdin pipe), the deadline still delivers its timeout error, but
/// the destructor waits for that write: close the transport first.
///
/// A search with `Limits::turnTime` > 0 has a deadline of turnTime + grace. At it the wrapped
/// engine's stop() is called. After one more grace the engine commits to delivering
/// ErrorEvent{"engine did not answer"}. The late engine events are dropped. startSearch returns
/// Busy until timeout delivery begins and the inner engine's terminal event has arrived. An
/// engine that never answers stays Busy; close it. No turnTime (or 0) means no deadline.
///
/// The terminal callback starts after all earlier callbacks for that search have returned.
/// The caller can release the sink once the terminal callback returns. Events reach the sink
/// from the wrapped engine's thread, or from a Scheduler task for the timeout error, with
/// the state mutex unlocked. The sink may call startSearch from either thread. A progress
/// callback that never returns also holds back the timeout error (and the destructor), and one
/// that makes the wrapped engine deliver its terminal event on the same thread deadlocks.
/// In a thread-free build, the host must call the engine and run timer tasks on one thread.
class DeadlineEngine final : public EnginePort, public CommandPort {
  public:
    /// Tuning for the deadline.
    struct Options {
        /// Slack on top of turnTime, and again after stop().
        std::chrono::milliseconds grace{2000};
    };

#if GOMO_HAS_THREADS
    /// Wraps `inner` with the default Options and a ThreadScheduler it owns. `inner` must outlive
    /// this object.
    explicit DeadlineEngine(EnginePort& inner);
    /// Wraps `inner` with the given Options and a ThreadScheduler it owns.
    DeadlineEngine(EnginePort& inner, Options options);
#endif
    /// Wraps `inner` and times it on `scheduler`, which must outlive this object. Its tasks may
    /// call stop() and deliver the timeout error, so they must run apart from one another (a task
    /// blocked in a stalled write must not hold back a later one).
    DeadlineEngine(EnginePort& inner, Options options, Scheduler& scheduler);
    /// Cancels the timers and waits for a running timer task; delivers no further event.
    ~DeadlineEngine() override;
    DeadlineEngine(const DeadlineEngine&)            = delete;
    DeadlineEngine& operator=(const DeadlineEngine&) = delete;

    /// Asks the wrapped engine.
    [[nodiscard]] bool supports(const Rules& rules) const override;
    /// Forwards to the wrapped engine; its errors pass through.
    [[nodiscard]] std::expected<void, EngineError> setRules(const Rules& rules) override;
    /// Starts the wrapped engine's search under a deadline. Returns Busy while a search runs or
    /// while a timed-out one waits for callbacks or still owes its answer.
    [[nodiscard]] std::expected<void, EngineError> startSearch(const Position& position,
                                                               const Limits&   limits,
                                                               EventSink&      sink) override;
    /// Forwards to the wrapped engine's stop().
    void stop() override;
    /// Returns the wrapped engine's declared capabilities.
    [[nodiscard]] Capabilities capabilities() const override;
    /// Forwards to the wrapped engine's requestStop().
    [[nodiscard]] StopResult requestStop() override;
    /// Returns the wrapped engine's learned identity, if any.
    [[nodiscard]] std::optional<EngineInfo> engineInfo() const override;
    /// Returns the engine's current lifecycle state, reflecting Desynced, Closed or Busy.
    [[nodiscard]] EngineState state() const override;
    /// Forwards to the wrapped engine once idle, including after a timed-out search has ended.
    [[nodiscard]] std::expected<void, EngineError> setOption(std::string_view name,
                                                             const Value&     value) override;
    /// Forwards to the wrapped engine; its errors pass through.
    [[nodiscard]] std::expected<void, EngineError> sendRaw(std::string_view line) override;

    /// Forwards to the wrapped engine when it is a CommandPort; Unsupported otherwise, and
    /// Unsupported with nothing kept or sent when the wrapped canExecute refuses it. A command
    /// gets no deadline (it has no Limits): bound a Search command with stop() or use Until.
    /// Busy while a timed-out search still owes its answer or its terminal callback runs
    /// (AUD-03), so nothing is written to an engine that may still be thinking.
    /// With force while a search of this object runs: calls the wrapped stop(), keeps the command
    /// and returns. When the search's terminal event has reached its sink, the command is passed
    /// to the wrapped engine from that thread, or from execute's thread if it is still inside
    /// stop() (an error then arrives as ErrorEvent on `sink`);
    /// startSearch and execute are Busy in between. If the search times out instead, the engine
    /// may still be thinking, so the command is never sent: `sink` gets ErrorEvent right after
    /// the timeout error. A second force while one is kept is Busy. Without a search of this
    /// object, force passes through to the wrapped engine. Destroying this object drops a kept
    /// command without an event.
    [[nodiscard]] std::expected<void, EngineError> execute(const Command& command, EventSink& sink,
                                                           CommandOptions options = {}) override;
    /// Asks the wrapped engine; false when it is not a CommandPort.
    [[nodiscard]] bool canExecute(const Command& command) const override;

  private:
    class Relay final : public EventSink {
      public:
        explicit Relay(DeadlineEngine& owner) : owner_(owner) {}
        void onEvent(const SearchEvent& event) override;

      private:
        DeadlineEngine& owner_;
    };

    void onInnerEvent(const SearchEvent& event);
    void finishSearch(detail::UniqueLock& lock, const SearchEvent& event, bool timedOut = false);
    void armTimer(std::chrono::milliseconds delay);  // mutex_ held
    void disarmTimer();                              // mutex_ held
    void onTimer(std::uint64_t generation);

    EnginePort&   inner_;
    const Options options_;
#if GOMO_HAS_THREADS
    std::unique_ptr<Scheduler> ownedScheduler_;  // set when no Scheduler was given
#endif
    Scheduler&                scheduler_;
    Relay                     relay_{*this};
    mutable detail::Mutex     mutex_;
    detail::ConditionVariable cv_;
    bool                      quit_{false};
    // The one live timer. A task whose generation differs is stale and does nothing.
    std::optional<Scheduler::TimerId> timer_;
    std::uint64_t                     timerGeneration_{0};
    std::size_t                       timerTasks_{0};  // scheduled and neither run nor cancelled
    EventSink*                        sink_{nullptr};  // the caller's sink while a search runs
    bool detached_{false};  // a search timed out and the engine has not answered it yet
    // A terminal event is claimed, waiting for progress callbacks.
    bool terminalPending_{false};
    // Progress callbacks running outside the mutex.
    std::size_t   progressCallbacks_{0};
    bool          stopSent_{false};
    std::uint64_t searchId_{0};

    // A command kept by execute(force) until this object's search ends.
    struct Queued {
        Command       command;
        EventSink*    sink;
        std::uint64_t id;
        bool          stopInFlight;  // execute is still inside inner_.stop()
        bool          delivered;     // the old sink has the search's terminal event
    };

    void passOn(Queued queued);

    CommandPort*          commands_{nullptr};  // inner_ as a CommandPort, or null
    std::optional<Queued> queued_{};
    std::uint64_t         queueId_{0};
    bool                  flushing_{false};  // a kept command waits to be, or is, passed on
};

}  // namespace gomo
