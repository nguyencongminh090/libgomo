#include "gomo/gomocup/gomocup_engine.hpp"

#include <algorithm>
#include <string>

#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/parse/gomocup_parser.hpp"

namespace gomo {

GomocupEngine::GomocupEngine(Transport& transport, parse::LineParser parser, RequestEncoder encoder,
                             GomocupFrames frames, encode::BlockRule blocks,
                             Capabilities capabilities, profile::OptionTable options,
                             profile::FatalErrorMatcher fatalError)
    : transport_(transport),
      parser_(parser ? std::move(parser) : parse::LineParser{parse::parseGomocupLine}),
      frames_(std::move(frames)), framed_(frames_.framer.kindCount() > 0),
      encoder_(std::move(encoder)), blocks_(std::move(blocks)), capabilities_(capabilities),
      options_(std::move(options)), fatalError_(std::move(fatalError)) {
    if (framed_) {
        // A frame never claims a line that ends a search (ADR-05 rule 5); a valid line cannot fail.
        static_cast<void>(frames_.framer.addTerminal(
            parse::codeLine("gomocup-terminal", [](std::string_view line) {
                return isTerminal(parse::parseGomocupLine(line));
            })));
    }
}

GomocupEngine::GomocupEngine(Transport& transport, Capabilities capabilities)
    : GomocupEngine(transport, {}, {}, {}, encode::gomocupBlocks(), capabilities) {}

std::expected<void, EngineError> GomocupEngine::open() {
    if (!transport_.start(*this)) return std::unexpected(EngineError::NotReady);
    detail::LockGuard lock(mutex_);
    opened_ = true;
    return {};
}

// LIVE-04: closed here, while the members still live, because the transport outlives this
// listener. close() delivers onClosed (the final events) before it returns.
GomocupEngine::~GomocupEngine() {
    if (opened_) transport_.close();
}

bool GomocupEngine::supports(const Rules& rules) const {
    // A custom encoder decides what it can send, and refuses the rest at startSearch.
    if (encoder_) return validate(rules).has_value();
    if (!rules.extensions.empty()) return false;
    return encode::gomocupRuleId(rules).has_value() && validate(rules).has_value();
}

std::expected<void, EngineError> GomocupEngine::setRules(const Rules& rules) {
    if (!supports(rules)) return std::unexpected(EngineError::Unsupported);
    detail::LockGuard lock(mutex_);
    rules_ = rules;
    return {};
}

std::expected<void, EngineError> GomocupEngine::startSearch(const Position& position,
                                                            const Limits& limits, EventSink& sink) {
    std::vector<std::string> lines;
    std::uint64_t            id      = 0;
    EventSink*               dropped = nullptr;
    // Held from the Busy check to the last line, so a forced YXSTOP follows the whole script.
    detail::UniqueLock writeLock(writeMutex_);
    {
        detail::LockGuard lock(mutex_);
        if (closed_ || desynced_) return std::unexpected(EngineError::NotReady);
        if (sink_) return std::unexpected(EngineError::Busy);
        // Built before any state changes: an encoder error leaves no sink set and sends nothing.
        const SearchRequest request{rules_, position, limits, rootExclusions_};
        auto                encoded =
            encoder_ ? encoder_(request) : encode::gomocupRequestWithOptions(request, options_);
        if (!encoded) return std::unexpected(encoded.error());
        lines     = std::move(*encoded);
        sink_     = &sink;
        position_ = position;
        id        = ++searchId_;
    }
    std::expected<void, EngineError> result{};
    if (!writeUnits(lines)) {
        detail::LockGuard lock(mutex_);
        // The search already ended (a close or terminal line gave the sink its terminal
        // event): that is its one outcome, so report success, not a second one (PORT-03).
        if (sink_ && searchId_ == id) {
            dropped = failLocked();
            result  = std::unexpected(EngineError::TransportFailed);
        }
    }
    writeLock.unlock();
    if (dropped) dropped->onEvent(ErrorEvent{"search could not be sent; command not sent"});
    return result;
}

void GomocupEngine::stop() {
    if (!capabilities_.canStop) return;
    detail::LockGuard writeLock(writeMutex_);  // never inside another thread's script
    {
        detail::LockGuard lock(mutex_);
        if (!sink_ || sink_ == &discard_) return;
    }
    (void)transport_.writeLine("YXSTOP");
}

Capabilities GomocupEngine::capabilities() const { return capabilities_; }

StopResult GomocupEngine::requestStop() {
    if (!capabilities_.canStop) return StopResult::Unsupported;
    stop();
    return StopResult::Sent;
}

std::optional<EngineInfo> GomocupEngine::engineInfo() const {
    detail::LockGuard lock(mutex_);
    return engineInfo_;
}

EngineState GomocupEngine::state() const {
    detail::LockGuard lock(mutex_);
    if (!opened_ || closed_) return EngineState::Closed;
    if (desynced_) return EngineState::Desynced;
    if (sink_) return EngineState::Busy;
    return EngineState::Ready;
}

std::expected<void, EngineError> GomocupEngine::setOption(std::string_view name,
                                                          const Value&     value) {
    // A progress callback can run while the search script still holds the write lock.
    {
        detail::LockGuard lock(mutex_);
        if (!opened_ || closed_ || desynced_) return std::unexpected(EngineError::NotReady);
        if (sink_) return std::unexpected(EngineError::Busy);
        if (name == kRootExclusionsOption) {
            if (!encoder_) return std::unexpected(EngineError::Unsupported);
            const auto* cells = std::get_if<std::vector<Coord>>(&value);
            if (!cells || std::ranges::any_of(*cells, [](Coord c) { return c.x < 0 || c.y < 0; })) {
                return std::unexpected(EngineError::Unsupported);
            }
            rootExclusions_ = *cells;
            return {};
        }
    }
    const auto* def = options_.find(name);
    if (!def) return std::unexpected(EngineError::Unsupported);
    if (name == kPvCountOption && capabilities_.maxMultiPv > 0) {
        const auto* count = std::get_if<std::int64_t>(&value);
        if (!count || *count > capabilities_.maxMultiPv) {
            return std::unexpected(EngineError::Unsupported);
        }
    }
    const auto line = profile::optionLine(*def, value);
    if (!line) return std::unexpected(EngineError::Unsupported);

    detail::LockGuard writeLock(writeMutex_);
    {
        detail::LockGuard lock(mutex_);
        if (closed_ || desynced_) return std::unexpected(EngineError::NotReady);
        if (sink_) return std::unexpected(EngineError::Busy);
    }
    if (!transport_.writeLine(*line)) return std::unexpected(EngineError::TransportFailed);
    return {};
}

std::expected<void, EngineError> GomocupEngine::sendRaw(std::string_view line) {
    detail::LockGuard writeLock(writeMutex_);
    if (!transport_.writeLine(line)) return std::unexpected(EngineError::TransportFailed);
    return {};
}

void GomocupEngine::onLine(std::string_view line) {
    if (framed_) {
        parse::FrameStep step = frames_.framer.feed(line);
        // An aborted frame's lines come first: they arrived before the line that cut it short.
        if (step.ended && !step.ended->complete()) replay(*step.ended);
        switch (step.role) {
        case parse::FrameRole::Open:
        case parse::FrameRole::Body: return;
        case parse::FrameRole::Close:
            if (frames_.toEvent) {
                deliver(line, frames_.toEvent(*step.ended));
            } else {
                replay(*step.ended);
                deliver(line, parser_(line));
            }
            return;
        case parse::FrameRole::Outside: break;
        }
    }
    if (auto info = parse::parseGomocupAbout(line)) {
        detail::LockGuard lock(mutex_);
        engineInfo_ = std::move(*info);
    }
    deliver(line, parser_(line));  // reader thread, outside the lock
}

void GomocupEngine::replay(const parse::Frame& frame) {
    deliver(frame.open, parser_(frame.open));
    for (const std::string& body : frame.body) deliver(body, parser_(body));
}

void GomocupEngine::deliver(std::string_view line, SearchEvent event) {
    // Only an explicit Gomocup ERROR line matching the profile can enter Desynced (ADR-08).
    const bool fatal = fatalError_ && std::holds_alternative<ErrorEvent>(event) &&
                       std::holds_alternative<ErrorEvent>(parse::parseGomocupLine(line)) &&
                       fatalError_(line);
    EventSink*                              sink    = nullptr;
    EventSink*                              dropped = nullptr;
    std::function<bool(const SearchEvent&)> until;
    std::uint64_t                           id      = 0;
    bool                                    claimed = false;
    {
        detail::LockGuard lock(mutex_);
        if (fatal) {
            desynced_ = true;
            event     = ErrorEvent{"engine desynced: " + std::string{line}};
        }
        sink = sink_;
        // Engine banner or reply outside a search; a None command's reply is not awaited.
        if (!sink || sink == &discard_) return;
        if (auto* info = std::get_if<InfoEvent>(&event); info && position_) {
            info->sideToMove = position_->sideToMove();
        }
        if (!fatal && std::holds_alternative<ErrorEvent>(event)) {
            // Engines such as Rapfi print non-fatal ERROR lines and still answer with a move.
            event = MessageEvent{std::string{line}};
        }
        if (auto* best = std::get_if<BestMoveEvent>(&event)) {
            // A Search command has no position to check against. A WALL cell takes no stone
            // (Position::play refuses it as Blocked), so it is as illegal as an occupied one.
            if (position_ &&
                (!position_->contains(best->coord) || position_->occupied(best->coord) ||
                 position_->blocked(best->coord))) {
                event = ErrorEvent{"engine returned an illegal move: " + std::string{line}};
            }
        }
        if (fatal) {
            // Fatal desync ends the running work and drops any queued forced command (ADR-08).
            dropped = failLocked();
        } else if (until_) {
            until = until_;  // a copy: the user's predicate runs outside the lock
            id    = searchId_;
        } else if (isTerminal(event)) {
            claimed = finishLocked();
        }
    }
    if (until && until(event)) {
        detail::LockGuard lock(mutex_);
        if (sink_ == sink && searchId_ == id) claimed = finishLocked();
    }
    sink->onEvent(event);
    if (dropped) dropped->onEvent(ErrorEvent{"engine desynced; command not sent"});
    if (!claimed) return;
    // Written only after the terminal event reached the old sink: Rapfi drops commands while
    // thinking. Whichever of this thread and execute (still writing YXSTOP) ends last writes it.
    bool flush = false;
    {
        detail::LockGuard lock(mutex_);
        if (queued_ && queued_->active) {
            queued_->delivered = true;
            flush              = !queued_->stopInFlight;
        }
    }
    if (flush) flushQueued();
}

void GomocupEngine::onClosed(CloseReason) {
    // Lines of a frame the close cut short reach the sink before its ErrorEvent.
    if (framed_) {
        if (auto open = frames_.framer.reset()) replay(*open);
    }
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

std::expected<void, EngineError> GomocupEngine::execute(const Command& command, EventSink& sink,
                                                        CommandOptions options) {
    if (!canExecute(command)) return std::unexpected(EngineError::Unsupported);
    auto               lines    = commandLines(command);
    const bool         none     = std::holds_alternative<Command::None>(command.completion);
    std::uint64_t      id       = 0;
    std::uint64_t      queuedId = 0;
    detail::UniqueLock writeLock(writeMutex_);  // over the Busy check and this call's writes
    {
        detail::LockGuard lock(mutex_);
        if (closed_ || desynced_) return std::unexpected(EngineError::NotReady);
        if (sink_) {
            // A None command being written cannot be stopped and has no terminal event to wait for.
            if (!options.force || queued_ || sink_ == &discard_) {
                return std::unexpected(EngineError::Busy);
            }
            queuedId = ++queueId_;
            // Copy-assigned into a local: copying the completion inside the braces trips a g++ 15
            // -O3 maybe-uninitialized false positive (BUILD-01).
            Queued next{std::move(lines), {}, &sink, queuedId, true, false, 0, false};
            next.completion = command.completion;
            queued_         = std::move(next);
        } else {
            id = beginCommand(command.completion, sink);
        }
    }
    if (id != 0) {
        EventSink* dropped = nullptr;
        auto       result  = writeCommand(lines, id, none, dropped);
        writeLock.unlock();
        if (dropped)
            dropped->onEvent(ErrorEvent{"command could not be sent; queued command not sent"});
        return result;
    }

    // Written outside mutex_: a transport may answer on this thread. If the move arrives
    // before YXSTOP is written, the side that finishes last (this thread or the reader, once the
    // old sink has its terminal event) writes the command, so YXSTOP never follows it.
    if (capabilities_.canStop) (void)transport_.writeLine("YXSTOP");
    writeLock.unlock();  // flushQueued takes it again
    bool flush = false;
    {
        detail::LockGuard lock(mutex_);
        if (queued_ && queued_->id == queuedId) {
            queued_->stopInFlight = false;
            flush                 = queued_->active && queued_->delivered;
        }
    }
    if (flush) flushQueued();
    return {};
}

// Caller holds the lock. Marks the engine Busy for a command and returns its search id.
std::uint64_t GomocupEngine::beginCommand(const Command::Completion& completion, EventSink& sink) {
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
// true if it claimed a queued command, to be written once the terminal event is delivered.
bool GomocupEngine::finishLocked() {
    sink_  = nullptr;
    until_ = nullptr;
    if (!queued_ || queued_->active) return false;
    queued_->active   = true;
    queued_->activeId = beginCommand(queued_->completion, *queued_->sink);
    return true;
}

// Writes the claimed queued command; a failure is reported on its sink, the one outcome left.
void GomocupEngine::flushQueued() {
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
    }
    bool       failed = false;
    EventSink* report = nullptr;
    {
        detail::LockGuard writeLock(writeMutex_);
        failed = !writeUnits(lines);
        detail::LockGuard lock(mutex_);
        if (queued_ && queued_->activeId == id) queued_.reset();
        // Not ours any more: a close or the command's own terminal event already ended it.
        const bool ours = searchId_ == id && sink_ == (none ? &discard_ : user);
        if (ours && none && !failed) sink_ = nullptr;
        if (ours && failed) {
            report = user;
            (void)failLocked();  // nothing else is queued while this command still was
        }
    }
    // After both locks are released: the sink may call back into the engine.
    if (report) report->onEvent(ErrorEvent{"command could not be sent"});
}

// Caller holds writeMutex_. Writes a command started on the caller's thread; errors are
// returned. `dropped` gets a queued command's sink, owed one ErrorEvent once the caller has
// released writeMutex_.
std::expected<void, EngineError> GomocupEngine::writeCommand(const std::vector<std::string>& lines,
                                                             std::uint64_t id, bool none,
                                                             EventSink*& dropped) {
    if (!writeUnits(lines)) {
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
    if (none) {
        detail::LockGuard lock(mutex_);
        if (sink_ == &discard_ && searchId_ == id) sink_ = nullptr;
    }
    return {};
}

// Caller holds writeMutex_. A block of `blocks_` goes out in one writeLines call (ADR-07).
bool GomocupEngine::writeUnits(const std::vector<std::string>& lines) {
    for (const encode::UnitRange& unit : encode::groupUnits(lines, blocks_)) {
        if (unit.end - unit.begin == 1) {
            if (!transport_.writeLine(lines[unit.begin])) return false;
            continue;
        }
        std::vector<std::string_view> views(lines.begin() + static_cast<std::ptrdiff_t>(unit.begin),
                                            lines.begin() + static_cast<std::ptrdiff_t>(unit.end));
        if (!transport_.writeLines(views)) return false;
    }
    return true;
}

// Caller holds mutex_. Ends the running work after a failed write. An unclaimed queued command
// has no terminal event left to follow, so it is taken out; the caller gives the returned sink
// one ErrorEvent after releasing every lock.
EventSink* GomocupEngine::failLocked() {
    sink_  = nullptr;
    until_ = nullptr;
    if (!queued_ || queued_->active) return nullptr;
    EventSink* dropped = queued_->sink;
    queued_.reset();
    return dropped;
}

}  // namespace gomo
