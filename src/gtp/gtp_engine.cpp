#include "gomo/gtp/gtp_engine.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <utility>
#include <variant>
#include <vector>

#include "gomo/gtp/gtp_encode.hpp"
#include "gomo/parse/gtp_parser.hpp"

namespace gomo {
namespace {

// True if the engine replies to `line`: GTP 2 (section 2.4) skips empty and comment lines.
bool getsReply(std::string_view line) {
    const auto first = line.find_first_not_of(" \t\r");
    return first != std::string_view::npos && line[first] != '#';
}

// Strips optional GTP id, blanks and trailing comment to identify `name` / `version` commands.
std::string_view gtpCommandWord(std::string_view line) {
    if (const auto hash = line.find('#'); hash != std::string_view::npos)
        line = line.substr(0, hash);
    const auto trim = [](std::string_view& s) {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) {
            s.remove_prefix(1);
        }
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
            s.remove_suffix(1);
        }
    };
    trim(line);
    std::size_t digits = 0;
    while (digits < line.size() && line[digits] >= '0' && line[digits] <= '9') ++digits;
    if (digits > 0 && digits < line.size() && (line[digits] == ' ' || line[digits] == '\t')) {
        line.remove_prefix(digits);
        trim(line);
    }
    return line;
}

}  // namespace

GtpEngine::GtpEngine(Transport& transport, parse::LineParser parser, RequestEncoder encoder,
                     Capabilities capabilities)
    : transport_(transport), parser_(std::move(parser)), customEncoder_(static_cast<bool>(encoder)),
      encoder_(customEncoder_ ? std::move(encoder) : RequestEncoder{[this](const SearchRequest& r) {
          return encode::defaultGtpRequest(r, analyzeInterval_);
      }}),
      capabilities_(capabilities) {
    // Cannot fail: one kind with a unique name and non-empty tests. No terminal test: in GTP
    // only a reply ends a search.
    (void)framer_.add(parse::gtpReplyFrame());
}

GtpEngine::GtpEngine(Transport& transport, Capabilities capabilities)
    : GtpEngine(transport, {}, {}, capabilities) {}

std::expected<void, EngineError> GtpEngine::open() {
    if (!transport_.start(*this)) return std::unexpected(EngineError::NotReady);
    opened_ = true;
    return {};
}

// LIVE-04: closed here, while the members still live, because the transport outlives this
// listener. close() delivers onClosed (the final events) before it returns.
GtpEngine::~GtpEngine() {
    if (opened_) transport_.close();
}

bool GtpEngine::supports(const Rules& rules) const {
    return validate(rules).has_value() &&
           (customEncoder_ || (rules.opening == OpeningRule::FreeOpen && rules.extensions.empty()));
}

std::expected<void, EngineError> GtpEngine::setRules(const Rules& rules) {
    if (!supports(rules)) return std::unexpected(EngineError::Unsupported);
    detail::LockGuard lock(mutex_);
    rules_ = rules;
    return {};
}

std::expected<void, EngineError> GtpEngine::startSearch(const Position& position,
                                                        const Limits& limits, EventSink& sink) {
    std::vector<std::string> lines;
    detail::LockGuard        writeLock(writeMutex_);
    {
        detail::LockGuard lock(mutex_);
        if (closed_) return std::unexpected(EngineError::NotReady);
        if (sink_) return std::unexpected(EngineError::Busy);

        // Nothing is sent for a request the encoder cannot express.
        auto commands = encoder_(SearchRequest{rules_, position, limits});
        if (!commands) return std::unexpected(commands.error());
        if (commands->empty() || !std::ranges::all_of(*commands, getsReply)) {
            return std::unexpected(EngineError::Unsupported);
        }

        analyzing_ = commands->back().starts_with("kata-genmove_analyze");
        firstId_   = nextId_;
        for (const auto& c : *commands) lines.push_back(std::format("{} {}", nextId_++, c));
        pending_.insert(pending_.end(), lines.size(), PendingKind::Search);
        lastId_   = nextId_ - 1;
        sink_     = &sink;
        position_ = position;
        // framer_ is kept: a raw reply being read now must still be framed to its blank line.
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (!transport_.writeLine(lines[i])) {
            detail::LockGuard lock(mutex_);
            // The unwritten lines are the newest entries; no reply can have taken them.
            const auto unwritten = std::min(lines.size() - i, pending_.size());
            pending_.erase(pending_.end() - static_cast<std::ptrdiff_t>(unwritten), pending_.end());
            // A close or a rejected setup command already gave the sink its terminal event: that
            // is the one outcome, so report success (PORT-03). writeMutex_ keeps any newer search
            // out until this call returns, so a set sink_ is still this call's.
            if (!sink_) return {};
            sink_ = nullptr;
            return std::unexpected(EngineError::TransportFailed);
        }
    }
    return {};
}

void GtpEngine::setAnalyze(std::optional<std::chrono::milliseconds> interval) {
    detail::LockGuard lock(mutex_);
    analyzeInterval_ = interval;
}

void GtpEngine::stop() {}  // See the class comment: a running genmove cannot be interrupted.

Capabilities GtpEngine::capabilities() const { return capabilities_; }

StopResult GtpEngine::requestStop() {
    if (!capabilities_.canStop) return StopResult::Unsupported;
    stop();
    return StopResult::Sent;
}

std::optional<EngineInfo> GtpEngine::engineInfo() const {
    detail::LockGuard lock(mutex_);
    return engineInfo_;
}

EngineState GtpEngine::state() const {
    detail::LockGuard lock(mutex_);
    if (!opened_ || closed_) return EngineState::Closed;
    if (sink_) return EngineState::Busy;
    return EngineState::Ready;
}

std::expected<void, EngineError> GtpEngine::sendRaw(std::string_view line) {
    const std::size_t replies = getsReply(line) ? 1 : 0;
    const auto        word    = replies ? gtpCommandWord(line) : std::string_view{};
    const PendingKind kind    = word == "name"      ? PendingKind::IdentifyName
                                : word == "version" ? PendingKind::IdentifyVersion
                                                    : PendingKind::Raw;
    detail::LockGuard writeLock(writeMutex_);
    {
        // Queued before the write: the reply may be read before writeLine returns.
        detail::LockGuard lock(mutex_);
        pending_.insert(pending_.end(), replies, kind);
    }
    if (!transport_.writeLine(line)) {
        detail::LockGuard lock(mutex_);
        const auto        unwritten = std::min(replies, pending_.size());
        pending_.erase(pending_.end() - static_cast<std::ptrdiff_t>(unwritten), pending_.end());
        return std::unexpected(EngineError::TransportFailed);
    }
    return {};
}

void GtpEngine::onReply(bool ok, std::optional<int> id, const std::string& text,
                        EventSink*& deliver, std::optional<SearchEvent>& event) {
    PendingKind kind = PendingKind::Search;
    if (!pending_.empty()) {
        kind = pending_.front();
        pending_.pop_front();
    }
    if (kind != PendingKind::Search) {
        if (ok && kind == PendingKind::IdentifyName) {
            if (!engineInfo_) engineInfo_.emplace();
            engineInfo_->name = text;
        } else if (ok && kind == PendingKind::IdentifyVersion) {
            if (!engineInfo_) engineInfo_.emplace();
            engineInfo_->version = text;
        }
        // The answer to a raw command, with or without an id: never the search's end.
        if (!sink_) return;
        std::string header = ok ? "=" : "?";
        if (id) header += std::to_string(*id);
        deliver = sink_;
        event   = MessageEvent{text.empty() ? header : header + " " + text};
        return;
    }
    if (!sink_) return;  // late reply of a search that already ended
    if (id && (*id < firstId_ || *id > lastId_)) return;  // stale reply of an earlier search
    auto finish = [&](SearchEvent e) {
        deliver = sink_;
        event   = std::move(e);
        // A queued command takes over at once: nothing may start before it is written.
        sink_ = queued_ ? static_cast<EventSink*>(&discard_) : nullptr;
    };
    if (!ok) return finish(ErrorEvent{text});
    if (!id) return finish(ErrorEvent{"engine reply carries no id"});
    if (*id != lastId_) return;  // setup command accepted

    std::string_view move = text;
    if (analyzing_) {  // the reply body ends with `play <vertex>`
        if (!move.starts_with("play ")) {
            return finish(ErrorEvent{"engine reply has no final play: " + text});
        }
        move.remove_prefix(5);
    }
    auto vertex = parse::parseGtpVertex(move, position_->width(), position_->height());
    if (!vertex) return finish(ErrorEvent{"engine returned an unreadable move: " + text});
    if (std::holds_alternative<parse::GtpPass>(*vertex)) return finish(PassEvent{});
    if (std::holds_alternative<parse::GtpResign>(*vertex)) return finish(ResignEvent{});
    const Coord c = std::get<Coord>(*vertex);
    if (position_->occupied(c)) {
        return finish(ErrorEvent{"engine returned an illegal move: " + text});
    }
    finish(BestMoveEvent{c});
}

void GtpEngine::onLine(std::string_view line) {
    if (parser_ && !line.empty()) {
        int searchId = 0;
        {
            detail::LockGuard lock(mutex_);
            // Check candidacy under the lock, then release it before invoking the user's parser
            // so the callback never runs while mutex_ is held.
            // A stale reply of an earlier search is not shown to this search's parser (AUD-04).
            const bool open  = framer_.isOpen();
            const bool stale = open && replyId_ && (*replyId_ < firstId_ || *replyId_ > lastId_);
            if (sink_ && !stale && (open || !parse::parseGtpResponseHeader(line))) {
                searchId = lastId_;
            }
        }
        if (searchId != 0) {
            SearchEvent custom = parser_(line);
            if (!std::holds_alternative<UnparsedEvent>(custom) && !isTerminal(custom)) {
                EventSink* deliver = nullptr;
                {
                    detail::LockGuard lock(mutex_);
                    if (sink_ && lastId_ == searchId) {
                        deliver = sink_;
                        if (auto* info = std::get_if<InfoEvent>(&custom); info && position_) {
                            info->sideToMove = position_->sideToMove();
                        }
                    }
                }
                if (deliver) deliver->onEvent(custom);
                return;
            }
        }
    }

    EventSink*                 deliver = nullptr;
    std::optional<SearchEvent> event;
    bool                       flush = false;
    {
        detail::LockGuard lock(mutex_);
        // Fed under mutex_: every test is gtpReplyFrame's own predicate (no caller code, no block).
        if (!framer_.isOpen()) {
            const parse::FrameStep step = framer_.feed(line);
            if (step.role == parse::FrameRole::Open) {
                replyId_ = parse::parseGtpResponseHeader(line)->id;
                return;
            }
            // Text outside a reply: free text while a search runs, otherwise a banner or late
            // output.
            if (!sink_ || line.empty()) return;
            deliver = sink_;
            event   = MessageEvent{std::string{line}};
        } else if (analyzing_ && replyId_ && *replyId_ == lastId_ && sink_ &&
                   line.starts_with("info ")) {
            // Streamed analysis line: report now, the reply is still open. Not fed, so it stays
            // out of the reply text and the final `play X` remains the whole move text.
            deliver = sink_;
            event   = parse::parseGtpAnalyzeLine(line, position_->width(), position_->height());
            if (auto* info = std::get_if<InfoEvent>(&*event); info && position_) {
                info->sideToMove = position_->sideToMove();
            }
        } else {
            const parse::FrameStep step = framer_.feed(line);
            // Body: the frame copied the line. Outside cannot happen while a frame is open, since
            // the body test accepts every non-empty line.
            if (step.role != parse::FrameRole::Close) return;
            const std::optional<parse::GtpReply> reply = parse::readGtpReply(*step.ended);
            if (!reply) return;  // never: the frame opened on a header line
            onReply(reply->ok, reply->id, reply->text, deliver, event);
            flush = sink_ == &discard_;
        }
    }
    if (deliver) deliver->onEvent(*event);
    if (flush) flushQueued();  // only after the terminal event reached the old sink
}

void GtpEngine::onClosed(CloseReason) {
    EventSink* sink    = nullptr;
    EventSink* dropped = nullptr;  // a queued command never written
    {
        detail::LockGuard lock(mutex_);
        closed_ = true;
        pending_.clear();
        sink  = sink_;
        sink_ = nullptr;
        if (queued_) dropped = queued_->sink;
        queued_.reset();
    }
    if (sink) sink->onEvent(ErrorEvent{"engine connection closed"});
    if (dropped) dropped->onEvent(ErrorEvent{"engine connection closed; command not sent"});
}

std::expected<void, EngineError> GtpEngine::execute(const Command& command, EventSink& sink,
                                                    CommandOptions options) {
    if (!canExecute(command)) return std::unexpected(EngineError::Unsupported);
    auto              lines = commandLines(command);
    detail::LockGuard writeLock(writeMutex_);
    {
        detail::LockGuard lock(mutex_);
        if (closed_) return std::unexpected(EngineError::NotReady);
        if (sink_) {
            // stop() cannot interrupt genmove: the command waits for the search's natural end.
            if (!options.force || queued_ || sink_ == &discard_) {
                return std::unexpected(EngineError::Busy);
            }
            queued_ = Queued{std::move(lines), &sink};
            return {};
        }
    }
    return writeCommand(lines);
}

// Caller holds writeMutex_. Each reply is queued as raw before its line is written (AUD-04).
std::expected<void, EngineError> GtpEngine::writeCommand(const std::vector<std::string>& lines) {
    for (const auto& l : lines) {
        const std::size_t replies = getsReply(l) ? 1 : 0;
        const auto        word    = replies ? gtpCommandWord(l) : std::string_view{};
        const PendingKind kind    = word == "name"      ? PendingKind::IdentifyName
                                    : word == "version" ? PendingKind::IdentifyVersion
                                                        : PendingKind::Raw;
        {
            detail::LockGuard lock(mutex_);
            pending_.insert(pending_.end(), replies, kind);
        }
        if (!transport_.writeLine(l)) {
            detail::LockGuard lock(mutex_);
            const auto        unwritten = std::min(replies, pending_.size());
            pending_.erase(pending_.end() - static_cast<std::ptrdiff_t>(unwritten), pending_.end());
            return std::unexpected(EngineError::TransportFailed);
        }
    }
    return {};
}

// Reader thread, after the search's terminal event was delivered and no lock is held.
void GtpEngine::flushQueued() {
    std::optional<Queued> queued;
    bool                  written = true;
    {
        detail::LockGuard writeLock(writeMutex_);
        {
            detail::LockGuard lock(mutex_);
            queued = std::exchange(queued_, std::nullopt);
        }
        written = !queued || writeCommand(queued->lines).has_value();
        detail::LockGuard lock(mutex_);
        if (sink_ == &discard_) sink_ = nullptr;
    }
    // After writeMutex_ is released: the sink may call back into the engine.
    if (!written) queued->sink->onEvent(ErrorEvent{"command could not be sent"});
}

bool GtpEngine::canExecute(const Command& command) const {
    return std::holds_alternative<Command::None>(command.completion) && command.block.empty() &&
           !command.terminator && CommandPort::canExecute(command);
}

}  // namespace gomo
