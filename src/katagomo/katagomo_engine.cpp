#include "gomo/katagomo/katagomo_engine.hpp"

#include <string>
#include <utility>
#include <vector>

#include "gomo/katagomo/katagomo_encode.hpp"
#include "gomo/parse/gomocup_parser.hpp"

namespace gomo {

KataGomoEngine::KataGomoEngine(Transport& transport, parse::LineParser parser,
                               RequestEncoder encoder, Capabilities capabilities)
    : transport_(transport),
      parser_(parser ? std::move(parser) : parse::LineParser{parse::parseGomocupLine}),
      customEncoder_(static_cast<bool>(encoder)),
      encoder_(customEncoder_ ? std::move(encoder)
                              : RequestEncoder{encode::defaultKataGomoRequest}),
      capabilities_(capabilities) {}

KataGomoEngine::KataGomoEngine(Transport& transport, Capabilities capabilities)
    : KataGomoEngine(transport, {}, {}, capabilities) {}

std::expected<void, EngineError> KataGomoEngine::open() {
    if (!transport_.start(*this)) return std::unexpected(EngineError::NotReady);
    opened_ = true;
    return {};
}

// LIVE-04: closed here, while the members still live, because the transport outlives this
// listener. close() delivers onClosed (the final events) before it returns.
KataGomoEngine::~KataGomoEngine() {
    if (opened_) transport_.close();
}

bool KataGomoEngine::supports(const Rules& rules) const {
    return validate(rules).has_value() &&
           (customEncoder_ || (rules.opening == OpeningRule::FreeOpen && rules.extensions.empty()));
}

std::expected<void, EngineError> KataGomoEngine::setRules(const Rules& rules) {
    if (!supports(rules)) return std::unexpected(EngineError::Unsupported);
    detail::LockGuard lock(mutex_);
    rules_ = rules;
    return {};
}

std::expected<void, EngineError> KataGomoEngine::startSearch(const Position& position,
                                                             const Limits&   limits,
                                                             EventSink&      sink) {
    std::vector<std::string> lines;
    std::uint64_t            id = 0;
    {
        detail::LockGuard lock(mutex_);
        if (closed_) return std::unexpected(EngineError::NotReady);
        if (sink_) return std::unexpected(EngineError::Busy);
        // Nothing is sent for a request the encoder cannot express.
        auto encoded = encoder_(SearchRequest{rules_, position, limits});
        if (!encoded) return std::unexpected(encoded.error());
        if (encoded->empty()) return std::unexpected(EngineError::Unsupported);
        lines     = std::move(*encoded);
        sink_     = &sink;
        position_ = position;
        id        = ++searchId_;
    }
    EventSink*                       dropped = nullptr;
    std::expected<void, EngineError> result{};
    for (const auto& l : lines) {
        if (!transport_.writeLine(l)) {
            detail::LockGuard lock(mutex_);
            // The search already ended (a close or terminal line gave the sink its terminal
            // event): that is its one outcome, so report success, not a second one (PORT-03).
            if (sink_ && searchId_ == id) {
                dropped = failLocked();
                result  = std::unexpected(EngineError::TransportFailed);
            }
            break;
        }
    }
    if (dropped) dropped->onEvent(ErrorEvent{"search could not be sent; command not sent"});
    return result;
}

void KataGomoEngine::stop() {}

Capabilities KataGomoEngine::capabilities() const { return capabilities_; }

StopResult KataGomoEngine::requestStop() {
    if (!capabilities_.canStop) return StopResult::Unsupported;
    stop();
    return StopResult::Sent;
}

std::optional<EngineInfo> KataGomoEngine::engineInfo() const {
    detail::LockGuard lock(mutex_);
    return engineInfo_;
}

EngineState KataGomoEngine::state() const {
    detail::LockGuard lock(mutex_);
    if (!opened_ || closed_) return EngineState::Closed;
    if (sink_) return EngineState::Busy;
    return EngineState::Ready;
}

std::expected<void, EngineError> KataGomoEngine::sendRaw(std::string_view line) {
    if (!transport_.writeLine(line)) return std::unexpected(EngineError::TransportFailed);
    return {};
}

void KataGomoEngine::onLine(std::string_view line) {
    if (line == "OK") return;  // reply to START, not an event
    if (auto info = parse::parseGomocupAbout(line)) {
        detail::LockGuard lock(mutex_);
        engineInfo_ = std::move(*info);
    }
    SearchEvent                             event = parser_(line);
    EventSink*                              sink  = nullptr;
    std::function<bool(const SearchEvent&)> until;
    std::uint64_t                           id    = 0;
    bool                                    flush = false;
    {
        detail::LockGuard lock(mutex_);
        sink = sink_;
        // Banner or reply outside a search; a None command's reply is not awaited.
        if (!sink || sink == &discard_) return;
        if (auto* info = std::get_if<InfoEvent>(&event); info && position_) {
            info->sideToMove = position_->sideToMove();
        }
        if (auto* best = std::get_if<BestMoveEvent>(&event)) {
            // A Search command has no position to check against.
            if (position_ &&
                (!position_->contains(best->coord) || position_->occupied(best->coord))) {
                event = ErrorEvent{"engine returned an illegal move: " + std::string{line}};
            }
        }
        if (until_) {
            until = until_;  // a copy: the user's predicate runs outside the lock
            id    = searchId_;
        } else if (isTerminal(event)) {
            flush = finishLocked();
        }
    }
    if (until && until(event)) {
        detail::LockGuard lock(mutex_);
        if (sink_ == sink && searchId_ == id) flush = finishLocked();
    }
    sink->onEvent(event);
    if (flush) flushQueued();  // only after the terminal event reached the old sink
}

void KataGomoEngine::onClosed(CloseReason) {
    EventSink* sink    = nullptr;
    EventSink* dropped = nullptr;  // a queued command that was never claimed
    {
        detail::LockGuard lock(mutex_);
        closed_ = true;
        sink    = sink_;
        sink_   = nullptr;
        until_  = nullptr;
        // A claimed None command reports on its own sink; a plain None write reports by return.
        if (sink == &discard_) sink = queued_ && queued_->active ? queued_->sink : nullptr;
        if (queued_ && !queued_->active) dropped = queued_->sink;
        queued_.reset();
    }
    if (sink) sink->onEvent(ErrorEvent{"engine connection closed"});
    if (dropped) dropped->onEvent(ErrorEvent{"engine connection closed; command not sent"});
}

std::expected<void, EngineError> KataGomoEngine::execute(const Command& command, EventSink& sink,
                                                         CommandOptions options) {
    if (!canExecute(command)) return std::unexpected(EngineError::Unsupported);
    auto          lines = commandLines(command);
    const bool    none  = std::holds_alternative<Command::None>(command.completion);
    std::uint64_t id    = 0;
    {
        detail::LockGuard lock(mutex_);
        if (closed_) return std::unexpected(EngineError::NotReady);
        if (sink_) {
            // A None command being written has no terminal event to wait for.
            if (!options.force || queued_ || sink_ == &discard_) {
                return std::unexpected(EngineError::Busy);
            }
            // stop() is a no-op here: the command waits for the search's natural end.
            // Copy-assigned into a local: copying the completion inside the braces trips a g++ 15
            // -O3 maybe-uninitialized false positive (BUILD-01).
            Queued next{std::move(lines), {}, &sink, false, 0};
            next.completion = command.completion;
            queued_         = std::move(next);
            return {};
        }
        id = beginCommand(command.completion, sink);
    }
    EventSink* dropped = nullptr;
    auto       result  = writeCommand(lines, id, none, dropped);
    if (dropped) dropped->onEvent(ErrorEvent{"command could not be sent; queued command not sent"});
    return result;
}

// Caller holds the lock. Marks the engine Busy for a command and returns its search id.
std::uint64_t KataGomoEngine::beginCommand(const Command::Completion& completion, EventSink& sink) {
    if (std::holds_alternative<Command::None>(completion)) {
        sink_ = &discard_;
    } else {
        sink_ = &sink;
        position_.reset();  // a command has no position: no illegal-move check
        const auto* until = std::get_if<Command::Until>(&completion);
        until_            = until ? until->done : nullptr;
    }
    return ++searchId_;
}

// Caller holds the lock. Ends the running search or command; a queued command takes its place
// at once, so nothing can start between this terminal event and the command's write. Returns
// true if the caller must write it (after delivering the terminal event).
bool KataGomoEngine::finishLocked() {
    sink_  = nullptr;
    until_ = nullptr;
    if (!queued_ || queued_->active) return false;
    queued_->active   = true;
    queued_->activeId = beginCommand(queued_->completion, *queued_->sink);
    return true;
}

// Writes the claimed queued command on the reader thread; a failure is reported on its sink.
void KataGomoEngine::flushQueued() {
    std::vector<std::string> lines;
    EventSink*               user = nullptr;
    std::uint64_t            id   = 0;
    bool                     none = false;
    {
        detail::LockGuard lock(mutex_);
        if (!queued_ || !queued_->active) return;
        lines = std::move(queued_->lines);
        user  = queued_->sink;
        id    = queued_->activeId;
        none  = std::holds_alternative<Command::None>(queued_->completion);
        // queued_ stays until the write ends, so a force meanwhile is Busy, as in GomocupEngine.
    }
    bool failed = false;
    for (const auto& l : lines) {
        if (!transport_.writeLine(l)) {
            failed = true;
            break;
        }
    }
    EventSink* report = nullptr;
    {
        detail::LockGuard lock(mutex_);
        if (queued_ && queued_->activeId == id) queued_.reset();
        const bool ours = searchId_ == id && sink_ == (none ? &discard_ : user);
        if (ours && none && !failed) sink_ = nullptr;
        if (ours && failed) {
            report = user;
            (void)failLocked();  // nothing else is queued while this command still was
        }
    }
    if (report) report->onEvent(ErrorEvent{"command could not be sent"});
}

// Writes a command started on the caller's thread; errors are returned. `dropped` gets a queued
// command's sink, owed one ErrorEvent once the caller holds no lock.
std::expected<void, EngineError> KataGomoEngine::writeCommand(const std::vector<std::string>& lines,
                                                              std::uint64_t id, bool none,
                                                              EventSink*& dropped) {
    for (const auto& l : lines) {
        if (!transport_.writeLine(l)) {
            detail::LockGuard lock(mutex_);
            if (none) {
                if (sink_ == &discard_ && searchId_ == id) dropped = failLocked();
                return std::unexpected(EngineError::TransportFailed);
            }
            // As in startSearch: an ended command already had its one outcome (PORT-03).
            if (!sink_ || searchId_ != id) return {};
            dropped = failLocked();
            return std::unexpected(EngineError::TransportFailed);
        }
    }
    if (none) {
        detail::LockGuard lock(mutex_);
        if (sink_ == &discard_ && searchId_ == id) sink_ = nullptr;
    }
    return {};
}

// Caller holds mutex_. Ends the running work after a failed write. An unclaimed queued command
// has no terminal event left to follow, so it is taken out; the caller gives the returned sink
// one ErrorEvent after releasing the lock.
EventSink* KataGomoEngine::failLocked() {
    sink_  = nullptr;
    until_ = nullptr;
    if (!queued_ || queued_->active) return nullptr;
    EventSink* dropped = queued_->sink;
    queued_.reset();
    return dropped;
}

}  // namespace gomo
