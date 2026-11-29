#include "core/session.hpp"

#include <algorithm>
#include <utility>

#include "core/coord_notation.hpp"
#include "core/text_escape.hpp"
#include "core/tokenizer.hpp"

namespace gomo::cli {

namespace {

// `cmd` arguments: typed like extension values, and a letter coordinate like `h8` becomes a Coord
// on this board (inferValue cannot, it does not know the height).
Value argValue(const std::string& text, int boardHeight) {
    Value value = inferValue(Token{text, 1, false});
    if (std::holds_alternative<std::string>(value)) {
        if (auto coord = parseCoord(text, boardHeight)) return *coord;
    }
    return value;
}

// The `--until <token>` match: a reply line that starts with the token, or a CustomEvent whose
// tag is the token (e.g. `about` for the ABOUT reply).
bool matchesToken(const SearchEvent& event, const std::string& token) {
    if (const auto* m = std::get_if<MessageEvent>(&event)) return m->text.starts_with(token);
    if (const auto* u = std::get_if<UnparsedEvent>(&event)) return u->line.starts_with(token);
    if (const auto* c = std::get_if<CustomEvent>(&event)) return c->tag == token;
    return false;
}

// The coordinate as typed, for an error about a cell that may be off the board.
std::string typedCoord(const CoordSpec& spec) {
    if (spec.form == CoordSpec::Form::Letter) {
        return columnLetters(spec.column) + std::to_string(spec.row);
    }
    return std::to_string(spec.column) + "," + std::to_string(spec.row);
}

// `name version` from the ABOUT reply's fields; a missing field is left out.
std::string aboutName(const CustomEvent& about) {
    std::string name;
    std::string version;
    for (const auto& [key, value] : about.fields) {
        const auto* text = std::get_if<std::string>(&value);
        if (!text) continue;
        if (key == "name") name = *text;
        // Rapfi appends its compiler and CPU flags after a space; the status bar keeps the number.
        if (key == "version") version = text->substr(0, text->find(' '));
    }
    if (name.empty()) return version.empty() ? std::string{} : "version " + version;
    return version.empty() ? name : name + " " + version;
}

}  // namespace

std::string describe(const SessionState::Closed& closed) {
    std::string text = "engine closed";
    if (closed.reason) {
        switch (*closed.reason) {
        case CloseReason::Eof: text += " (end of output)"; break;
        case CloseReason::Requested: text += " (closed by request)"; break;
        case CloseReason::LineTooLong: text += " (line too long)"; break;
        case CloseReason::IoError: text += " (i/o error)"; break;
        }
    }
    if (closed.exitStatus) {
        text += *closed.exitStatus < 0 ? ", signal " + std::to_string(-*closed.exitStatus)
                                       : ", exit status " + std::to_string(*closed.exitStatus);
    }
    return text + ": engine restart";
}

std::string_view describe(EngineError error) noexcept {
    switch (error) {
    case EngineError::Unsupported: return "the engine cannot express this request";
    case EngineError::Busy: return "engine is busy";
    case EngineError::NotReady: return "engine is not ready";
    case EngineError::TransportFailed: return "could not write to the engine";
    }
    return "engine error";
}

Session::Session(Game game, EventQueue& queue, EngineFactory factory)
    : game_(std::move(game)), queue_(queue), factory_(std::move(factory)) {}

// The stack goes first: its destructor closes the transport, so no engine thread is left that
// could push for this session's requests.
Session::~Session() { link_.reset(); }

std::expected<void, SessionError> Session::start() { return restart(); }

std::expected<void, SessionError> Session::restart() {
    // Planning "Teardown": close and destroy the old stack before the new generation, so every
    // item it pushes while closing carries the old number and is dropped at the next drain.
    link_.reset();
    restartRequested_ = false;
    untilSink_        = nullptr;
    pending_.reset();
    const Generation generation = queue_.nextGeneration();
    engineName_.clear();
    if (!factory_) {
        state_ = SessionState::Closed{};
        return refuse(std::string{"no engine configured"});
    }
    auto built = factory_(queue_, generation);
    if (!built) {
        state_ = SessionState::Closed{};
        return refuse(std::move(built.error()));
    }
    link_ = std::move(*built);
    // The old engine's close text ("...: engine restart") no longer applies.
    error_.reset();
    state_ = SessionState::Idle{};
    resetReports();
    return {};
}

std::expected<void, SessionError> Session::identify() {
    if (auto ready = engineReady(); !ready) return std::unexpected(ready.error());
    if (!std::holds_alternative<SessionState::Idle>(state_)) {
        return std::unexpected(SessionError{std::string{describe(EngineError::Busy)}});
    }
    const ProtocolCommands& protocol = link_->protocol();
    Command                 command  = protocol.about();
    auto*                   until    = std::get_if<Command::Until>(&command.completion);
    if (!until) return std::unexpected(refuse(EngineError::Unsupported).error());
    const std::uint64_t id   = ++nextId_;
    RequestSink&        sink = link_->newSink(id);
    until->done = sink.until(std::move(until->done), [&protocol](const SearchEvent& e) {
        return protocol.isNudgeReply(e);
    });
    if (auto sent = link_->commands().execute(command, sink); !sent) {
        return std::unexpected(refuse(sent.error()).error());
    }
    // Busy like a `cmd --until`: `go` is refused by the session, `stop` cancels and nudges.
    state_     = SessionState::Busy{id};
    untilSink_ = &sink;
    return {};
}

std::optional<std::uint64_t> Session::pendingId() const noexcept {
    if (pending_) return pending_->id;
    return std::nullopt;
}

std::expected<void, LoadError> Session::loadScript(std::string_view script) {
    return game_.load(script);
}

std::optional<Coord> Session::bestMove() const {
    if (best_ && searched_ && *searched_ == game_.position()) return best_;
    return std::nullopt;
}

std::vector<Coord> Session::shownPv() const {
    if (!requested_ || *requested_ != game_.position()) return {};
    return analysis_.bestLine();
}

bool Session::analysisCurrent() const { return requested_ && *requested_ == game_.position(); }

void Session::resetReports() {
    info_.reset();
    analysis_.clear();
    analysisEnd_ = AnalysisEnd::None;
    customs_.clear();
}

std::expected<void, SessionError> Session::jumpTo(int ply) {
    if (auto jumped = game_.jumpTo(ply); !jumped) {
        return std::unexpected(refuse(jumped.error().text).error());
    }
    return {};
}

std::expected<void, SessionError> Session::refuse(EngineError error) {
    return refuse(std::string{describe(error)});
}

std::expected<void, SessionError> Session::refuse(std::string text) {
    error_ = text;
    return std::unexpected(SessionError{std::move(text)});
}

std::expected<void, SessionError> Session::engineReady() const {
    // CLI-16: the stack is about to be torn down; a request sent now would only be cut off.
    if (restartRequested_) return std::unexpected(SessionError{"engine is restarting"});
    if (const auto* closed = std::get_if<SessionState::Closed>(&state_)) {
        return std::unexpected(SessionError{describe(*closed)});
    }
    if (!link_) return std::unexpected(SessionError{"engine is not started"});
    return {};
}

std::uint64_t Session::activeId() const noexcept {
    if (const auto* s = std::get_if<SessionState::Searching>(&state_)) return s->id;
    if (const auto* s = std::get_if<SessionState::Analyzing>(&state_)) return s->id;
    if (const auto* s = std::get_if<SessionState::Busy>(&state_)) return s->id;
    if (const auto* s = std::get_if<SessionState::Stopping>(&state_)) return s->id;
    return 0;
}

std::expected<Handled, SessionError> Session::handle(const Action& action) {
    if (const auto* go = std::get_if<Go>(&action)) return this->go(*go);
    if (const auto* cells = std::get_if<Analyze>(&action)) return analyze(*cells);
    if (const auto* cmd = std::get_if<Cmd>(&action)) return command(*cmd);
    if (const auto* call = std::get_if<ExtCall>(&action)) return extension(*call);
    if (std::holds_alternative<Stop>(action)) return stop();
    if (const auto* line = std::get_if<Raw>(&action)) return raw(*line);
    if (std::holds_alternative<EngineRestart>(action)) {
        if (auto restarted = restart(); !restarted) return std::unexpected(restarted.error());
        return Handled::Done;
    }
    if (std::holds_alternative<Save>(action) || std::holds_alternative<Load>(action) ||
        std::holds_alternative<Quit>(action) || std::holds_alternative<Help>(action)) {
        return Handled::Shell;
    }
    if (std::holds_alternative<PlayBest>(action)) {
        const auto best = bestMove();
        if (!best) {
            auto refused = refuse(std::string{"no best move for this position"});
            return std::unexpected(refused.error());
        }
        if (auto played = game_.play(*best); !played) {
            auto refused = refuse(played.error().text);
            return std::unexpected(refused.error());
        }
        return Handled::Done;
    }
    return boardAction(action);
}

std::expected<Handled, SessionError> Session::boardAction(const Action& action) {
    // Applied to a copy first: a rule the engine cannot express is refused before the game
    // changes (planning F5 `rule`, Unsupported shown inline).
    Game next = game_;
    if (auto applied = next.apply(action); !applied) {
        auto refused = refuse(applied.error().text);
        return std::unexpected(refused.error());
    }
    const bool rulesChanged = next.rules() != game_.rules();
    if (rulesChanged && link_ && !std::holds_alternative<SessionState::Closed>(state_) &&
        (!link_->engine().supports(next.rules()) || !link_->protocol().supports(next.rules()))) {
        auto refused = refuse(EngineError::Unsupported);
        return std::unexpected(refused.error());
    }
    game_ = std::move(next);
    return Handled::Done;
}

std::expected<Handled, SessionError> Session::go(const Go& go) {
    if (auto ready = engineReady(); !ready) return std::unexpected(ready.error());
    // Only NoAnswer and Idle reach the library: in NoAnswer it answers Busy until the engine
    // finally answers (AUD-03), and that Busy is shown, never retried.
    if (!std::holds_alternative<SessionState::Idle>(state_) &&
        !std::holds_alternative<SessionState::NoAnswer>(state_)) {
        return std::unexpected(refuse(EngineError::Busy).error());
    }
    Limits        limits   = go.limits;
    const Limits& defaults = game_.limits();
    if (!go.timeGiven) limits.turnTime = defaults.turnTime;
    if (!limits.matchTime) limits.matchTime = defaults.matchTime;
    if (!limits.maxDepth) limits.maxDepth = defaults.maxDepth;
    if (!limits.maxNodes) limits.maxNodes = defaults.maxNodes;

    EnginePort& engine = link_->engine();
    if (auto set = engine.setRules(game_.rules()); !set) {
        return std::unexpected(refuse(set.error()).error());
    }
    const std::uint64_t id   = ++nextId_;
    RequestSink&        sink = link_->newSink(id);
    if (auto started = engine.startSearch(game_.position(), limits, sink); !started) {
        return std::unexpected(refuse(started.error()).error());
    }
    state_     = SessionState::Searching{id};
    searchId_  = id;
    searched_  = game_.position();
    requested_ = game_.position();
    best_.reset();
    resetReports();
    result_.reset();
    return Handled::Done;
}

std::expected<Handled, SessionError> Session::analyze(const Analyze& analyze) {
    if (auto ready = engineReady(); !ready) return std::unexpected(ready.error());
    // Off-board cells are refused here (nothing sent); occupied and blocked ones go to the
    // engine, whose per-entry ERROR the user sees (AUD-08 YXANALZ).
    std::vector<Coord> cells;
    for (const CoordSpec& spec : analyze.cells) {
        const Coord c = resolve(spec, game_.size().height);
        if (c.x < 0 || c.y < 0 || c.x >= game_.size().width || c.y >= game_.size().height) {
            return std::unexpected(refuse(typedCoord(spec) + " is off the board").error());
        }
        cells.push_back(c);
    }
    const bool searching = std::holds_alternative<SessionState::Searching>(state_);
    if (!searching && !std::holds_alternative<SessionState::Idle>(state_) &&
        !std::holds_alternative<SessionState::NoAnswer>(state_)) {
        return std::unexpected(refuse(EngineError::Busy).error());
    }
    const ProtocolCommands& protocol = link_->protocol();
    const SearchRequest     request{game_.rules(), game_.position(), game_.limits()};
    auto                    built = protocol.analyze(request, cells);
    if (!built) return std::unexpected(refuse(built.error()).error());
    auto* until = std::get_if<Command::Until>(&built->completion);
    if (!until) return std::unexpected(refuse(EngineError::Unsupported).error());

    const std::uint64_t id   = ++nextId_;
    RequestSink&        sink = link_->newSink(id);
    until->done = sink.until(std::move(until->done), [&protocol](const SearchEvent& e) {
        return protocol.isNudgeReply(e);
    });
    // Over a search this is the planning's force: the library sends YXSTOP and writes the
    // analysis only after the search's move reached its sink.
    const std::uint64_t over = searching ? activeId() : 0;
    if (auto sent = link_->commands().execute(*built, sink, {.force = searching}); !sent) {
        return std::unexpected(refuse(sent.error()).error());
    }
    if (over != 0) {
        pending_ = Pending{id, SessionState::Analyzing{id}, &sink, game_.position()};
        state_   = SessionState::Stopping{over};
    } else {
        state_     = SessionState::Analyzing{id};
        untilSink_ = &sink;
        requested_ = game_.position();
        resetReports();
    }
    return Handled::Done;
}

std::expected<Handled, SessionError> Session::command(const Cmd& cmd) {
    if (auto ready = engineReady(); !ready) return std::unexpected(ready.error());
    Command command{.name = cmd.name};
    for (const auto& arg : cmd.args) command.args.push_back(argValue(arg, game_.size().height));
    RequestSink::Predicate done;
    if (cmd.until) {
        const ProtocolCommands* protocol = &link_->protocol();
        done                             = [protocol, token = *cmd.until](const SearchEvent& e) {
            return isTerminal(e) || protocol->isErrorReply(e) || matchesToken(e, token);
        };
    }
    return run(std::move(command), std::move(done), cmd.force);
}

void Session::setExtensions(std::vector<ExtCommandDef> commands) {
    extensions_ = std::move(commands);
    extensionNames_.clear();
    for (const auto& def : extensions_) extensionNames_.push_back(def.name);
}

std::expected<Handled, SessionError> Session::extension(const ExtCall& call) {
    const auto def = std::ranges::find(extensions_, call.name, &ExtCommandDef::name);
    if (def == extensions_.end()) {
        return std::unexpected(refuse("unknown extension command '" + call.name + "'").error());
    }
    if (auto ready = engineReady(); !ready) return std::unexpected(ready.error());
    auto args = commandArgs(*def, call.args, game_.size().width, game_.size().height);
    if (!args) return std::unexpected(refuse(std::move(args.error())).error());
    const ProtocolCommands* protocol = &link_->protocol();
    auto                    built =
        protocol->extension(*def, *args, {game_.rules(), game_.position(), game_.limits()});
    if (!built) return std::unexpected(refuse(built.error()).error());
    RequestSink::Predicate done;
    if (def->until) {
        // A terminal event always ends it too, so a stray move never leaves the session Busy.
        done = [protocol, until = *def->until](const SearchEvent& e) {
            if (isTerminal(e) || (until.error && protocol->isErrorReply(e))) return true;
            if (const auto* c = std::get_if<CustomEvent>(&e)) {
                if (std::ranges::contains(until.customTags, c->tag)) return true;
            }
            return std::ranges::any_of(until.tokens,
                                       [&](const std::string& t) { return matchesToken(e, t); });
        };
    }
    return run(std::move(*built), std::move(done), call.force || def->force);
}

std::expected<Handled, SessionError> Session::run(Command command, RequestSink::Predicate done,
                                                  bool force) {
    const bool          until = static_cast<bool>(done);
    const std::uint64_t id    = ++nextId_;
    RequestSink&        sink  = link_->newSink(id);
    if (until) {
        const ProtocolCommands* protocol = &link_->protocol();
        command.completion =
            Command::Until{sink.until(std::move(done), [protocol](const SearchEvent& e) {
                return protocol->isNudgeReply(e);
            })};
    }
    if (!link_->commands().canExecute(command)) {
        return std::unexpected(refuse(EngineError::Unsupported).error());
    }
    const std::uint64_t   over = force ? activeId() : 0;
    SessionState::Variant next = SessionState::Idle{};
    if (until) next = SessionState::Busy{id};
    // A running Until is not ended by YXSTOP when its engine is idle: cancel it and nudge after
    // the library has queued this command (planning "Risks", YXSTOP row). Only after: a refused
    // force (Busy) must leave it as it was, or it could no longer end on its own reply (CLI-15).
    // Until the cancel lands the reader thread still asks its own predicate, which also ends on
    // a terminal event; a cancel on an Until that ended meanwhile is never read.
    RequestSink* stuck = over != 0 ? untilSink_ : nullptr;
    if (auto sent = link_->commands().execute(command, sink, {.force = force}); !sent) {
        return std::unexpected(refuse(sent.error()).error());
    }
    if (stuck) {
        stuck->cancel();
        (void)link_->engine().sendRaw(link_->protocol().nudgeLine());
    }
    if (over != 0) {
        pending_ = Pending{id, next, until ? &sink : nullptr, std::nullopt};
        if (until) pending_->position = game_.position();
        state_ = SessionState::Stopping{over};
    } else if (until) {
        state_     = next;
        untilSink_ = &sink;
        requested_ = game_.position();
        resetReports();
    }
    return Handled::Done;
}

void Session::cancelUntil(std::uint64_t id) {
    if (!untilSink_ || untilSink_->requestId() != id) return;
    untilSink_->cancel();
    // YXSTOP ends a thinking engine's analysis with its move; the nudge ends one whose engine is
    // idle, because during an Until every line reaches the predicate (gomocup_engine.cpp).
    link_->engine().stop();
    (void)link_->engine().sendRaw(link_->protocol().nudgeLine());
}

std::expected<Handled, SessionError> Session::stop() {
    if (auto ready = engineReady(); !ready) return std::unexpected(ready.error());
    if (const auto* s = std::get_if<SessionState::Searching>(&state_)) {
        const std::uint64_t id = s->id;
        link_->engine().stop();
        state_ = SessionState::Stopping{id};
        return Handled::Done;
    }
    std::uint64_t id = 0;
    if (const auto* s = std::get_if<SessionState::Analyzing>(&state_)) id = s->id;
    if (const auto* s = std::get_if<SessionState::Busy>(&state_)) id = s->id;
    if (id != 0) {
        cancelUntil(id);
        state_ = SessionState::Stopping{id};
        return Handled::Done;
    }
    if (const auto* s = std::get_if<SessionState::Stopping>(&state_)) {
        // A second stop repeats the request; an engine that drops lines while thinking may
        // have missed the first nudge.
        if (untilSink_) {
            cancelUntil(s->id);
        } else {
            link_->engine().stop();
        }
        return Handled::Done;
    }
    return std::unexpected(refuse(std::string{"nothing to stop"}).error());
}

std::expected<Handled, SessionError> Session::raw(const Raw& raw) {
    if (auto ready = engineReady(); !ready) return std::unexpected(ready.error());
    if (auto sent = link_->engine().sendRaw(raw.line); !sent) {
        return std::unexpected(refuse(sent.error()).error());
    }
    return Handled::Done;
}

std::vector<QueueItem> Session::processEvents() {
    std::vector<QueueItem> items = queue_.drain();
    for (const auto& item : items) {
        if (const auto* event = std::get_if<EngineEvent>(&item)) {
            onEngineEvent(*event);
        } else if (const auto* closed = std::get_if<Closed>(&item)) {
            // Sticky: the adapter's "connection closed" errors come after this item and must
            // not move the state back to Idle (event_queue.hpp rule 4).
            const SessionState::Closed state{closed->reason, closed->exitStatus};
            state_     = state;
            untilSink_ = nullptr;
            pending_.reset();
            error_ = describe(state);
        }
    }
    return items;
}

void Session::onEngineEvent(const EngineEvent& item) {
    const SearchEvent& event = item.event;
    // Errors of any request are shown, also of one that no longer drives the state (a kept
    // command after a timeout, a None command whose write failed). In Closed and NoAnswer the
    // session's own text (exit status, "engine restart") stays; the console still has the line.
    const bool keep = std::holds_alternative<SessionState::Closed>(state_) ||
                      std::holds_alternative<SessionState::NoAnswer>(state_);
    // CLI-13: engine text is escaped where it is kept, so no view-model ever holds a raw ESC or
    // C1 control. The events stay raw: replies and --until tokens are matched on them.
    if (const auto* error = std::get_if<ErrorEvent>(&event); error && !keep) {
        error_ = escapeControls(error->message);
    }
    if (link_ && link_->protocol().isErrorReply(event)) {
        if (const auto* message = std::get_if<MessageEvent>(&event)) {
            error_ = escapeControls(message->text);
        }
    }
    // Any identification reply names the engine, also the reply to a stop nudge.
    if (const auto* custom = std::get_if<CustomEvent>(&event); custom && custom->tag == "about") {
        if (auto name = aboutName(*custom); !name.empty()) {
            engineName_ = escapeControls(name, kEngineNameMaxChars);
        }
    }
    if (item.requestId == 0 || item.requestId != activeId()) return;
    if (const auto* info = std::get_if<InfoEvent>(&event)) {
        info_ = *info;
        // Also the shown best line: the report keeps the last one (AnalysisReport::bestLine).
        analysis_.add(*info);
    }
    // F8 custom area: the latest event per tag, in first-seen order so rows do not jump. `about`
    // is identify's and the stop nudge's reply, not a parse rule's (CLI-14).
    if (const auto* custom = std::get_if<CustomEvent>(&event); custom && custom->tag != "about") {
        const auto kept = std::ranges::find(customs_, custom->tag, &CustomEvent::tag);
        if (kept != customs_.end()) {
            *kept = *custom;
        } else {
            customs_.push_back(*custom);
        }
    }
    // An analysis ended by a reply instead of a search result: say why (no valid cell, or no
    // YXANALZ at all) in the analysis panel. lastError() keeps the ERROR line of a rejected
    // list and names the missing command plainly.
    if (item.last && !isTerminal(event) && link_ &&
        std::holds_alternative<SessionState::Analyzing>(state_)) {
        analysisEnd_ = link_->protocol().analysisEnd(event);
        if (analysisEnd_ == AnalysisEnd::Unsupported) error_ = "analysis unsupported by the engine";
    }
    if (item.last || isTerminal(event)) endRequest(event, item.requestId == searchId_);
}

void Session::endRequest(const SearchEvent& event, bool search) {
    untilSink_ = nullptr;
    if (search && isTerminal(event)) {
        result_ = event;
        if (const auto* best = std::get_if<BestMoveEvent>(&event)) best_ = best->coord;
    }
    if (link_ && link_->isNoAnswer(event)) {
        // A command kept over this search is failed by the library right after (DeadlineEngine
        // contract); it never runs, so it is dropped here too.
        pending_.reset();
        state_ = SessionState::NoAnswer{};
        error_ = "engine did not answer: engine restart";
        return;
    }
    if (pending_) {
        state_     = pending_->next;
        untilSink_ = pending_->sink;
        // Like the unforced path: only an Until owns the panel; a plain command leaves the ended
        // request's report and position, so its best line stays drawn (CLI-17).
        if (pending_->position) {
            requested_ = pending_->position;
            resetReports();
        }
        pending_.reset();
        return;
    }
    state_ = SessionState::Idle{};
}

}  // namespace gomo::cli
