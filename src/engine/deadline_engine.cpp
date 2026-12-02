#include "gomo/engine/deadline_engine.hpp"

#include <utility>
#include <variant>

namespace gomo {

DeadlineEngine::DeadlineEngine(EnginePort& inner, Options options, Scheduler& scheduler)
    : inner_(inner), options_(options), scheduler_(scheduler),
      commands_(dynamic_cast<CommandPort*>(&inner_)) {}

DeadlineEngine::~DeadlineEngine() {
    detail::UniqueLock lock(mutex_);
    quit_ = true;
    disarmTimer();
    // A task that already started finishes (it may be inside a blocked stop()).
    cv_.wait(lock, [this] { return timerTasks_ == 0; });
}

bool DeadlineEngine::supports(const Rules& rules) const { return inner_.supports(rules); }

std::expected<void, EngineError> DeadlineEngine::setRules(const Rules& rules) {
    return inner_.setRules(rules);
}

std::expected<void, EngineError> DeadlineEngine::sendRaw(std::string_view line) {
    return inner_.sendRaw(line);
}

void DeadlineEngine::stop() { inner_.stop(); }

Capabilities DeadlineEngine::capabilities() const { return inner_.capabilities(); }

StopResult DeadlineEngine::requestStop() { return inner_.requestStop(); }

std::optional<EngineInfo> DeadlineEngine::engineInfo() const { return inner_.engineInfo(); }

EngineState DeadlineEngine::state() const {
    const EngineState innerState = inner_.state();
    if (innerState == EngineState::Closed || innerState == EngineState::Desynced) {
        return innerState;
    }
    detail::LockGuard lock(mutex_);
    if (detached_ || terminalPending_ || flushing_ || sink_) return EngineState::Busy;
    return innerState;
}

std::expected<void, EngineError> DeadlineEngine::setOption(std::string_view name,
                                                           const Value&     value) {
    {
        detail::LockGuard lock(mutex_);
        if (detached_ || terminalPending_ || flushing_ || sink_) {
            return std::unexpected(EngineError::Busy);
        }
    }
    return inner_.setOption(name, value);
}

std::expected<void, EngineError> DeadlineEngine::startSearch(const Position& position,
                                                             const Limits&   limits,
                                                             EventSink&      sink) {
    std::uint64_t id = 0;
    {
        detail::LockGuard lock(mutex_);
        if (detached_ || terminalPending_ || flushing_ || sink_) {
            return std::unexpected(EngineError::Busy);
        }
        // Installed before the call: the engine may deliver events before it returns.
        sink_     = &sink;
        id        = ++searchId_;
        stopSent_ = false;
        disarmTimer();
        if (limits.turnTime && limits.turnTime->count() > 0) {
            armTimer(*limits.turnTime + options_.grace);
        }
    }
    auto started = inner_.startSearch(position, limits, relay_);
    if (!started) {
        std::optional<Queued> dropped;
        {
            detail::LockGuard lock(mutex_);
            // The engine may already have ended the search through the relay (an adapter whose
            // transport closes mid-start does), and the sink may have started a newer search
            // from that callback or another thread. Clear only this call's search (CORE-04).
            if (searchId_ == id) {
                // A command forced over a search that never started has no terminal to wait for;
                // if the search did end through the relay, finishSearch owns the command.
                if (sink_) dropped = std::exchange(queued_, std::nullopt);
                sink_ = nullptr;
                disarmTimer();
            }
        }
        if (dropped) dropped->sink->onEvent(ErrorEvent{"search failed to start; command not sent"});
    }
    return started;
}

void DeadlineEngine::Relay::onEvent(const SearchEvent& event) { owner_.onInnerEvent(event); }

void DeadlineEngine::onInnerEvent(const SearchEvent& event) {
    const bool         terminal = isTerminal(event);
    detail::UniqueLock lock(mutex_);
    if (detached_) {  // events of a search that timed out
        if (terminal) detached_ = false;
        return;
    }
    if (!sink_) return;
    if (terminal) {
        finishSearch(lock, event);
        return;
    }

    struct ProgressCallback {
        DeadlineEngine& engine;
        ~ProgressCallback() {
            detail::LockGuard lock(engine.mutex_);
            if (--engine.progressCallbacks_ == 0 && engine.terminalPending_) {
                engine.cv_.notify_all();
            }
        }
    };
    auto* sink = sink_;
    ++progressCallbacks_;
    lock.unlock();
    const ProgressCallback callback{*this};
    sink->onEvent(event);
}

void DeadlineEngine::finishSearch(detail::UniqueLock& lock, const SearchEvent& event,
                                  bool timedOut) {
    // Claim the terminal event now. Keep startSearch Busy until in-flight progress returns,
    // even if the timed-out engine answers while delivery is pending.
    auto* sink = std::exchange(sink_, nullptr);
    disarmTimer();
    terminalPending_ = true;
    cv_.wait(lock, [this] { return progressCallbacks_ == 0; });
    terminalPending_ = false;
    // A kept command follows this terminal event. After a timeout the engine may still be
    // thinking and would drop it (AUD-03, AUD-08), so it is failed, never written; detached_
    // keeps this object Busy. Otherwise flushing_ keeps it Busy until the command is passed on.
    std::optional<Queued> dropped;
    const bool            kept = queued_.has_value() && !timedOut;
    if (timedOut) dropped = std::exchange(queued_, std::nullopt);
    if (kept) flushing_ = true;
    lock.unlock();
    sink->onEvent(event);
    if (dropped) dropped->sink->onEvent(ErrorEvent{"engine did not answer; command not sent"});
    if (!kept) return;
    // Passed on only now that the old sink has its terminal event, by whichever of this thread
    // and execute (still inside stop()) ends last.
    std::optional<Queued> ready;
    lock.lock();
    if (queued_) {
        queued_->delivered = true;
        if (!queued_->stopInFlight) ready = std::exchange(queued_, std::nullopt);
    } else {
        flushing_ = false;  // defensive: nothing left to pass on
    }
    lock.unlock();
    if (ready) passOn(std::move(*ready));
}

std::expected<void, EngineError> DeadlineEngine::execute(const Command& command, EventSink& sink,
                                                         CommandOptions options) {
    // Checked up front: a command kept during a search must not fail later for its shape.
    if (!canExecute(command)) return std::unexpected(EngineError::Unsupported);
    std::uint64_t queuedId = 0;
    {
        detail::LockGuard lock(mutex_);
        // A timed-out engine may still be thinking: nothing is written until it answers (AUD-03).
        if (detached_ || terminalPending_ || flushing_) return std::unexpected(EngineError::Busy);
        if (sink_) {
            if (!options.force || queued_) return std::unexpected(EngineError::Busy);
            queuedId = ++queueId_;
            // Field by field, completion assigned last: a whole-Command copy or copy-assign trips
            // g++ 15 -O3 false positives (BUILD-01). The structured binding names every Command
            // field, so a new field is a compile error here instead of a silently dropped value.
            const auto& [name, lines, args, block, terminator, completion] = command;
            Queued next{{name, lines, args, block, terminator, {}}, &sink, queuedId, true, false};
            next.command.completion = completion;
            queued_                 = std::move(next);
        }
    }
    if (queuedId == 0) return commands_->execute(command, sink, options);

    inner_.stop();  // outside the lock: an engine may answer on this thread
    std::optional<Queued> released;
    {
        detail::LockGuard lock(mutex_);
        if (queued_ && queued_->id == queuedId) {
            queued_->stopInFlight = false;
            if (queued_->delivered) released = std::exchange(queued_, std::nullopt);
        }
    }
    if (released) passOn(std::move(*released));
    return {};
}

bool DeadlineEngine::canExecute(const Command& command) const {
    return commands_ && commands_->canExecute(command);
}

// Hands a kept command to the wrapped engine after this object's search ended.
void DeadlineEngine::passOn(Queued queued) {
    auto sent = commands_->execute(queued.command, *queued.sink, {});
    {
        detail::LockGuard lock(mutex_);
        flushing_ = false;
    }
    if (!sent) queued.sink->onEvent(ErrorEvent{"command could not be sent"});
}

// Schedules the next deadline step; a task of an older generation does nothing.
void DeadlineEngine::armTimer(std::chrono::milliseconds delay) {
    const std::uint64_t generation = ++timerGeneration_;
    ++timerTasks_;
    timer_ = scheduler_.schedule(delay, [this, generation] { onTimer(generation); });
}

// Invalidates the live timer; if its task never started, it is accounted for here.
void DeadlineEngine::disarmTimer() {
    ++timerGeneration_;
    if (!timer_) return;
    if (scheduler_.cancel(*timer_)) {
        --timerTasks_;
        cv_.notify_all();
    }
    timer_.reset();
}

// First step at turnTime + grace: stop() the engine. Second, one grace later: give up on it.
void DeadlineEngine::onTimer(std::uint64_t generation) {
    struct Done {
        DeadlineEngine& engine;
        ~Done() {
            detail::LockGuard lock(engine.mutex_);
            --engine.timerTasks_;
            engine.cv_.notify_all();
        }
    };
    const Done done{*this};

    detail::UniqueLock lock(mutex_);
    if (quit_ || generation != timerGeneration_ || !sink_) return;
    timer_.reset();  // this task is the timer that fired
    if (!stopSent_) {
        stopSent_ = true;
        // The next timer is armed before stop(): stop() can block behind a write that a full
        // stdin pipe stalls (TRANS-02), and the timeout must still be reached.
        armTimer(options_.grace);
        lock.unlock();
        inner_.stop();
        return;
    }
    // sink_ is set here: every path that clears sink_ also disarms the timer.
    detached_ = true;
    finishSearch(lock, ErrorEvent{"engine did not answer"}, true);
}

}  // namespace gomo
