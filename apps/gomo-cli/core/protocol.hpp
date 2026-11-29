// What the wiring layer gives the session (app core layer, planning gomo-cli "Module layout" and
// "Thread model"): the protocol's own commands, one request sink per request, and one engine
// stack behind the ports. The core names no protocol, process or adapter type; it sees only
// EnginePort, CommandPort and these interfaces.
//
// Threads: RequestSink::onEvent and the predicates built by RequestSink::until run on the engine
// threads (reader, watchdog, or the UI thread when a call fails on it) and only push onto the
// EventQueue or read atomics. Everything else here belongs to the UI thread.
#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "core/event_queue.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/core/coord.hpp"
#include "gomo/core/engine_port.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::cli {

/// How an engine reply ends an analysis command without a search result.
enum class AnalysisEnd {
    None,         ///< The reply does not end the analysis (a per-entry error, a progress line).
    NoValidMove,  ///< The engine rejected every listed cell and starts no search.
    Unsupported   ///< The engine has no analysis command.
};

/// Protocol-specific commands and reply shapes, so the session never spells a protocol line.
class ProtocolCommands {
  public:
    virtual ~ProtocolCommands() = default;

    /// Builds the analysis command for `request` restricted to `candidates`, as an Until command
    /// whose predicate ends it on a terminal event or on a reply analysisEnd() classifies; other
    /// error replies (one rejected cell) do not end it. The position is set up without starting
    /// a search. Errors: Unsupported when the protocol cannot express the request.
    [[nodiscard]] virtual std::expected<Command, EngineError> analyze(
        const SearchRequest& request, std::span<const Coord> candidates) const = 0;

    /// Classifies `event` for a running analysis: None unless it ends the analysis without a
    /// result. Pure and stateless, so it may run in an Until predicate on the reader thread.
    [[nodiscard]] virtual AnalysisEnd analysisEnd(const SearchEvent& event) const = 0;

    /// Builds the engine identification command (Until; ends on its reply or an error reply).
    [[nodiscard]] virtual Command about() const = 0;

    /// Returns the line sent to end a stuck Until command: its reply reaches the predicate.
    [[nodiscard]] virtual std::string_view nudgeLine() const = 0;

    /// True when `event` is the reply to nudgeLine().
    [[nodiscard]] virtual bool isNudgeReply(const SearchEvent& event) const = 0;

    /// True when `event` is an engine error reply that does not end a search by itself (for
    /// Gomocup an `ERROR` line, which the adapter turns into a MessageEvent).
    [[nodiscard]] virtual bool isErrorReply(const SearchEvent& event) const = 0;

    /// True when this protocol can express `rules`. Used by `:rule` to validate inline when a
    /// custom RequestEncoder is installed (where EnginePort::supports() accepts any Rules).
    [[nodiscard]] virtual bool supports(const Rules& rules) const;

    /// Builds the lines of extension command `def` with its typed `args` (commandArgs), using
    /// `request` for `setup=position` and `block=position`. The completion is left None: the
    /// session sets it from `def.until` (profile::completion). Errors: Unsupported (the default,
    /// for a protocol without extension commands) when the protocol cannot express it.
    [[nodiscard]] virtual std::expected<Command, EngineError> extension(
        const profile::CommandDef& def, std::span<const Value> args,
        const SearchRequest& request) const;
};

/// The sink of one session request: pushes every event onto the queue with its request id.
/// Owned by the engine stack until the stack is destroyed, so a late event never reaches freed
/// memory (planning thread model rule 6). onEvent and the until() predicate run on engine
/// threads; cancel() runs on the UI thread. Both only touch atomics and the leaf-locked queue.
class RequestSink final : public EventSink {
  public:
    /// The Until predicate type of Command::Until.
    using Predicate = std::function<bool(const SearchEvent&)>;

    /// Stamps every event with `generation` and `requestId`. `queue` must outlive this.
    RequestSink(EventQueue& queue, Generation generation, std::uint64_t requestId);

    /// Pushes EngineEvent{generation, id, event, last}; `last` is true for a terminal event and
    /// for the event the until() predicate accepted. Any thread; never blocks beyond the queue.
    void onEvent(const SearchEvent& event) override;

    /// Wraps `done` into this request's Until predicate. Before cancel() it asks `done`. After
    /// cancel() it ends only on a terminal event or on an event `afterCancel` accepts (the nudge
    /// reply), so a late progress line of a thinking engine does not end it while the engine still
    /// owes its move. The returned predicate refers to this sink, which outlives the engine.
    [[nodiscard]] Predicate until(Predicate done, Predicate afterCancel);

    /// Asks the until() predicate to end the request at the next suitable line. UI thread.
    void cancel() noexcept { cancelled_.store(true); }
    /// True once cancel() was called.
    [[nodiscard]] bool cancelled() const noexcept { return cancelled_.load(); }
    /// The session's id of this request.
    [[nodiscard]] std::uint64_t requestId() const noexcept { return requestId_; }

  private:
    EventQueue&       queue_;
    Generation        generation_;
    std::uint64_t     requestId_;
    std::atomic<bool> cancelled_{false};
    // Set by the predicate, read by the onEvent call for the same event right after it.
    std::atomic<bool> accepted_{false};
};

/// One running engine stack (transport, adapter, deadline) built by the wiring. Destroying it
/// closes the transport first, then the engines, then the sinks (planning "Teardown"); it may
/// block for up to about 2 x the process grace. UI thread only.
class EngineLink {
  public:
    virtual ~EngineLink() = default;

    /// The search port (behind a deadline).
    [[nodiscard]] virtual EnginePort& engine() = 0;
    /// The command port of the same engine.
    [[nodiscard]] virtual CommandPort& commands() = 0;
    /// The protocol's commands for this engine.
    [[nodiscard]] virtual const ProtocolCommands& protocol() const = 0;
    /// Creates the sink of request `requestId`; it lives as long as this stack.
    [[nodiscard]] virtual RequestSink& newSink(std::uint64_t requestId) = 0;
    /// True when `event` is the deadline's "engine did not answer" error: the engine stays Busy.
    [[nodiscard]] virtual bool isNoAnswer(const SearchEvent& event) const = 0;
};

/// Builds and starts an engine stack whose items carry `generation`. Errors: one line for the
/// user (spawn failure, adapter not ready). Called on the UI thread.
using EngineFactory = std::function<std::expected<std::unique_ptr<EngineLink>, std::string>(
    EventQueue& queue, Generation generation)>;

}  // namespace gomo::cli
