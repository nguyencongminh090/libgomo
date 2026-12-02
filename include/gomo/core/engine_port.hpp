#pragma once

#include <expected>
#include <optional>
#include <string_view>

#include "gomo/core/capabilities.hpp"
#include "gomo/core/engine_info.hpp"
#include "gomo/core/limits.hpp"
#include "gomo/core/position.hpp"
#include "gomo/core/rules.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/core/value.hpp"

namespace gomo {

/// Why an EnginePort call was refused. A refused call never starts a search.
enum class EngineError {
    Unsupported,      ///< The engine cannot express the request; nothing was sent.
    Busy,             ///< A search is already running.
    NotReady,         ///< The engine is not started, is desynced, or has gone away.
    TransportFailed,  ///< Writing to the engine failed.
};

/// Lifecycle state of an EnginePort (ADR-08).
enum class EngineState {
    Ready,     ///< Idle and ready to accept a search or command.
    Busy,      ///< Running a search or command.
    Desynced,  ///< A fatal engine error broke protocol synchronization; respawn required.
    Closed,    ///< Not started or the engine connection has closed.
};

/// Receives what an engine reports during a search. Called from the adapter's own thread.
class EventSink {
  public:
    virtual ~EventSink() = default;
    /// Handles one event. Called once per event, in arrival order; must not block for long,
    /// since it holds up reading the engine's output.
    virtual void onEvent(const SearchEvent& event) = 0;
};

/// The one interface applications use to talk to an engine, whatever protocol it speaks.
class EnginePort {
  public:
    virtual ~EnginePort() = default;

    /// True if `rules` can be expressed in this engine's protocol.
    [[nodiscard]] virtual bool supports(const Rules& rules) const = 0;

    /// Sets the rules for the following searches.
    /// Unsupported combinations return Unsupported and send nothing.
    [[nodiscard]] virtual std::expected<void, EngineError> setRules(const Rules& rules) = 0;

    /// Starts a search and returns at once. Events go to `sink`, which must outlive the search.
    /// The search ends with exactly one terminal event: best move, swap, pass, resign or error.
    /// Errors: Busy while a search runs, NotReady when the engine is gone, Unsupported when the
    /// position or limits cannot be expressed, TransportFailed when the request cannot be sent.
    [[nodiscard]] virtual std::expected<void, EngineError> startSearch(const Position& position,
                                                                       const Limits&   limits,
                                                                       EventSink&      sink) = 0;

    /// Asks the engine to end the running search early. Harmless when none is running.
    /// May be called from any thread. An engine whose protocol cannot interrupt a search lets it
    /// run to its own end; the terminal event still arrives.
    virtual void stop() = 0;

    /// Returns the engine's declared capabilities (ADR-08).
    /// Defaulted to an all-unknown Capabilities{} so existing EnginePort implementers stay valid.
    [[nodiscard]] virtual Capabilities capabilities() const { return Capabilities{}; }

    /// Requests the engine to interrupt a running search, reporting whether stop is supported.
    /// Returns StopResult::Unsupported without calling stop() when capabilities().canStop is
    /// false; otherwise calls stop() and returns StopResult::Sent.
    [[nodiscard]] virtual StopResult requestStop() {
        if (!capabilities().canStop) return StopResult::Unsupported;
        stop();
        return StopResult::Sent;
    }

    /// Returns the identity learned from the engine's identification reply, or empty if none has
    /// been received yet (ADR-08).
    [[nodiscard]] virtual std::optional<EngineInfo> engineInfo() const { return std::nullopt; }

    /// Returns the engine's current lifecycle state (ADR-08).
    /// Defaulted to EngineState::Ready so existing EnginePort implementers stay valid.
    [[nodiscard]] virtual EngineState state() const { return EngineState::Ready; }

    /// Sends a typed engine setting. Unknown options and invalid values return Unsupported.
    /// Returns Busy while searching. A successful write does not wait for acknowledgment.
    [[nodiscard]] virtual std::expected<void, EngineError> setOption(std::string_view,
                                                                     const Value&) {
        return std::unexpected(EngineError::Unsupported);
    }

    /// Sends a line as is. Replies arrive as events (usually MessageEvent or UnparsedEvent);
    /// nothing is promised. Errors: TransportFailed when the line cannot be written.
    [[nodiscard]] virtual std::expected<void, EngineError> sendRaw(std::string_view line) = 0;
};

}  // namespace gomo
