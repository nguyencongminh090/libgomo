// CLI-05: the session state machine against the scripted fake engine through the real stack
// (ProcessTransport -> RawLogTransport -> GomocupEngine -> DeadlineEngine). The test thread plays
// the UI thread: it waits on the queue's wake, then drains with processEvents().
#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../support/search_requests.hpp"
#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/protocol.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "core/view_models.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/engine/blocking_search.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace std::chrono_literals;
using gomo::BestMoveEvent;
using gomo::BoardLayout;
using gomo::CloseReason;
using gomo::Command;
using gomo::Coord;
using gomo::CustomEvent;
using gomo::ErrorEvent;
using gomo::InfoEvent;
using gomo::Limits;
using gomo::MessageEvent;
using gomo::Position;
using gomo::SearchEvent;
using gomo::SearchRequest;
using gomo::UnparsedEvent;
using gomo::cli::EngineEvent;
using gomo::cli::EngineFactory;
using gomo::cli::EngineLink;
using gomo::cli::EngineStack;
using gomo::cli::EngineStackOptions;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::Handled;
using gomo::cli::LineDirection;
using gomo::cli::LineKind;
using gomo::cli::Panel;
using gomo::cli::QueueItem;
using gomo::cli::RawLine;
using gomo::cli::RequestSink;
using gomo::cli::Session;
using gomo::cli::SessionState;

namespace {

using Lines = std::vector<std::string>;

const std::string kFixture = std::string{GOMO_FIXTURE_DIR} + "/rapfi-normal-partial.txt";

EngineStackOptions fakeOptions(Lines args, std::chrono::milliseconds grace = 300ms) {
    EngineStackOptions options;
    options.process.program = GOMO_FAKE_GOMOCUP;
    options.process.args    = std::move(args);
    options.deadline.grace  = grace;
    return options;
}

// The UI side of one session: a wake-driven wait, the drained items, and Action helpers.
struct Rig {
    std::mutex               mutex;
    std::condition_variable  cv;
    std::uint64_t            wakes{0};
    EventQueue               queue{[this] {
        {
            std::scoped_lock lock(mutex);
            ++wakes;
        }
        cv.notify_all();
    }};
    std::vector<QueueItem>   log;
    std::unique_ptr<Session> session;

    explicit Rig(Lines args, std::chrono::milliseconds grace = 300ms,
                 std::optional<std::chrono::milliseconds> turnTime = 5000ms)
        : Rig(gomocupFactory(fakeOptions(std::move(args), grace)), turnTime) {}
    explicit Rig(EngineFactory factory, std::optional<std::chrono::milliseconds> turnTime) {
        auto game = Game::create();
        REQUIRE(game);
        game->setLimits(Limits{.turnTime = turnTime});
        session = std::make_unique<Session>(std::move(*game), queue, std::move(factory));
        REQUIRE(session->start());
    }
    ~Rig() { session.reset(); }  // closes the engine before the queue goes
    Rig(const Rig&)            = delete;
    Rig& operator=(const Rig&) = delete;

    void pump() {
        auto items = session->processEvents();
        log.insert(log.end(), items.begin(), items.end());
    }

    // Drains until `done` holds; waits for the next wake in between (edge-triggered, so the
    // count is read before draining). False after `limit`.
    template <class Pred> bool waitFor(Pred done, std::chrono::milliseconds limit = 10s) {
        const auto deadline = std::chrono::steady_clock::now() + limit;
        for (;;) {
            std::uint64_t seen = 0;
            {
                std::scoped_lock lock(mutex);
                seen = wakes;
            }
            pump();
            if (done()) return true;
            std::unique_lock lock(mutex);
            if (!cv.wait_until(lock, deadline, [&] { return wakes != seen; })) {
                lock.unlock();
                pump();
                return done();
            }
        }
    }

    template <class S> bool waitState(std::chrono::milliseconds limit = 10s) {
        return waitFor([this] { return std::holds_alternative<S>(session->state()); }, limit);
    }

    template <class S> [[nodiscard]] bool in() const {
        return std::holds_alternative<S>(session->state());
    }

    std::expected<Handled, gomo::cli::SessionError> act(std::string_view line) {
        auto action = gomo::cli::parseCommand(line);
        REQUIRE(action);
        return session->handle(*action);
    }

    [[nodiscard]] Lines lines(LineDirection direction) const {
        Lines out;
        for (const auto& item : log) {
            if (const auto* raw = std::get_if<RawLine>(&item); raw && raw->direction == direction) {
                out.push_back(raw->text);
            }
        }
        return out;
    }

    // Index of the first raw line in the log with this direction and text, or log.size().
    [[nodiscard]] std::size_t indexOf(LineDirection direction, std::string_view text) const {
        for (std::size_t i = 0; i < log.size(); ++i) {
            const auto* raw = std::get_if<RawLine>(&log[i]);
            if (raw && raw->direction == direction && raw->text == text) return i;
        }
        return log.size();
    }

    [[nodiscard]] bool sawError(std::string_view message) const {
        return std::ranges::any_of(log, [&](const QueueItem& item) {
            const auto* event = std::get_if<EngineEvent>(&item);
            const auto* error = event ? std::get_if<ErrorEvent>(&event->event) : nullptr;
            return error && error->message == message;
        });
    }
};

bool contains(const Lines& lines, std::string_view text) {
    return std::ranges::find(lines, text) != lines.end();
}

// CLI-15: refuses every forced command with Busy, as GomocupEngine does while another force is
// queued (that window is too short to hit on purpose); everything else reaches the real stack.
class RefusingCommands final : public gomo::CommandPort {
  public:
    explicit RefusingCommands(gomo::CommandPort& inner) : inner_(inner) {}
    std::expected<void, gomo::EngineError> execute(const Command& command, gomo::EventSink& sink,
                                                   gomo::CommandOptions options) override {
        if (options.force) return std::unexpected(gomo::EngineError::Busy);
        return inner_.execute(command, sink, options);
    }
    [[nodiscard]] bool canExecute(const Command& command) const override {
        return inner_.canExecute(command);
    }

  private:
    gomo::CommandPort& inner_;
};

class RefusingLink final : public EngineLink {
  public:
    explicit RefusingLink(std::unique_ptr<EngineLink> inner)
        : inner_(std::move(inner)), commands_(inner_->commands()) {}
    gomo::EnginePort&                                engine() override { return inner_->engine(); }
    gomo::CommandPort&                               commands() override { return commands_; }
    [[nodiscard]] const gomo::cli::ProtocolCommands& protocol() const override {
        return inner_->protocol();
    }
    RequestSink& newSink(std::uint64_t requestId) override { return inner_->newSink(requestId); }
    [[nodiscard]] bool isNoAnswer(const SearchEvent& event) const override {
        return inner_->isNoAnswer(event);
    }

  private:
    std::unique_ptr<EngineLink> inner_;
    RefusingCommands            commands_;
};

EngineFactory refusingForce(EngineFactory inner) {
    return [inner = std::move(inner)](EventQueue& queue, gomo::cli::Generation generation)
               -> std::expected<std::unique_ptr<EngineLink>, std::string> {
        auto link = inner(queue, generation);
        if (!link) return std::unexpected(std::move(link.error()));
        return std::make_unique<RefusingLink>(std::move(*link));
    };
}

}  // namespace

TEST_CASE("cli05_search: go searches, shows the best move and does not play it") {
    Rig r({"--replay", kFixture});
    REQUIRE(r.act("go"));
    CHECK(r.in<SessionState::Searching>());
    REQUIRE(r.waitState<SessionState::Idle>());

    CHECK(r.session->bestMove() == Coord{4, 4});
    CHECK(r.session->game().record().empty());
    REQUIRE(r.session->lastInfo());
    CHECK(r.session->lastInfo()->depth.has_value());
    REQUIRE(r.session->lastResult());
    CHECK(std::get<BestMoveEvent>(*r.session->lastResult()).coord == Coord{4, 4});
    // `go` without time= uses the --time default; the console sees every line both ways.
    const Lines sent = r.lines(LineDirection::Sent);
    CHECK(contains(sent, "START 15"));
    CHECK(contains(sent, "INFO timeout_turn 5000"));
    CHECK(contains(sent, "BEGIN"));
    CHECK(contains(r.lines(LineDirection::Received), "4,4"));

    REQUIRE(r.act("play best"));
    CHECK(std::vector<Coord>(r.session->game().record().begin(),
                             r.session->game().record().end()) == std::vector<Coord>{{4, 4}});
    CHECK_FALSE(r.session->bestMove());  // the position changed
    CHECK_FALSE(r.act("play best"));
}

TEST_CASE("cli05_search: a best move is hidden after the position changes during the search") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.act("play h8"));
    REQUIRE(r.act("stop"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->lastResult().has_value());
    CHECK_FALSE(r.session->bestMove());
}

TEST_CASE("cli05_stop: stop ends an unlimited search with its move") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    CHECK(r.in<SessionState::Searching>());
    CHECK_FALSE(r.act("go"));  // busy, refused without retry
    CHECK(r.in<SessionState::Searching>());
    REQUIRE(r.act("stop"));
    CHECK(r.in<SessionState::Stopping>());
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove() == Coord{7, 7});
    const Lines sent = r.lines(LineDirection::Sent);
    CHECK(contains(sent, "YXSTOP"));
    CHECK_FALSE(std::ranges::any_of(
        sent, [](const std::string& l) { return l.starts_with("INFO timeout_turn"); }));
    CHECK_FALSE(r.act("stop"));  // nothing to stop
}

TEST_CASE("cli05_force: analyze over a search waits for its move, then analyzes") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.act("analyze h8"));
    CHECK(r.in<SessionState::Stopping>());
    CHECK(r.session->pendingId().has_value());
    REQUIRE(r.waitState<SessionState::Analyzing>());
    // The reader thread writes the analysis (YXBOARD..DONE, YXANALZ..DONE) after the old move.
    REQUIRE(
        r.waitFor([&] { return std::ranges::count(r.lines(LineDirection::Sent), "DONE") == 2; }));
    CHECK_FALSE(r.session->pendingId());
    // The old search's move is shown, not played, and arrived before the analysis was written.
    CHECK(r.session->bestMove() == Coord{7, 7});
    CHECK(r.session->game().record().empty());
    const std::size_t stop  = r.indexOf(LineDirection::Sent, "YXSTOP");
    const std::size_t move  = r.indexOf(LineDirection::Received, "7,7");
    const std::size_t analz = r.indexOf(LineDirection::Sent, "YXANALZ");
    CHECK(stop < move);
    CHECK(move < analz);
    CHECK(analz < r.log.size());
    CHECK(r.indexOf(LineDirection::Sent, "YXBOARD") < analz);

    // The analysis thinks until stopped: cancel + YXSTOP + nudge end it.
    REQUIRE(r.act("stop"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.indexOf(LineDirection::Sent, "ABOUT") < r.log.size());
}

TEST_CASE("cli05_force: cmd --force over a search queues an Until command") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.act("cmd ABOUT --until about --force"));
    CHECK(r.in<SessionState::Stopping>());
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove() == Coord{7, 7});
    const bool aboutEnded = std::ranges::any_of(r.log, [](const QueueItem& item) {
        const auto* event = std::get_if<EngineEvent>(&item);
        return event && event->last && std::holds_alternative<CustomEvent>(event->event);
    });
    CHECK(aboutEnded);
    CHECK(r.indexOf(LineDirection::Received, "7,7") < r.indexOf(LineDirection::Sent, "ABOUT"));
}

TEST_CASE("cli05_force: cmd --force over a stuck Until cancels it, nudges, then runs") {
    Rig r({});
    REQUIRE(r.act("cmd INFO foo 1 --until NEVER"));
    CHECK(r.in<SessionState::Busy>());
    REQUIRE(r.act("cmd ABOUT --until about --force"));
    CHECK(r.in<SessionState::Stopping>());
    REQUIRE(r.waitState<SessionState::Idle>());
    // Wire order: YXSTOP and the nudge from the force, the nudge's reply ends the stuck command,
    // and only then is the queued ABOUT written.
    std::vector<std::size_t> abouts;
    std::vector<std::size_t> replies;
    for (std::size_t i = 0; i < r.log.size(); ++i) {
        const auto* raw = std::get_if<RawLine>(&r.log[i]);
        if (!raw) continue;
        if (raw->direction == LineDirection::Sent && raw->text == "ABOUT") abouts.push_back(i);
        if (raw->direction == LineDirection::Received && raw->kind == LineKind::Custom) {
            replies.push_back(i);
        }
    }
    REQUIRE(abouts.size() == 2);
    REQUIRE_FALSE(replies.empty());
    CHECK(r.indexOf(LineDirection::Sent, "YXSTOP") < abouts[0]);
    CHECK(replies[0] < abouts[1]);
}

TEST_CASE("cli05_error: an ERROR line during a search is shown and does not end it") {
    Rig r({"--search-error"});
    REQUIRE(r.act("go"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->lastError() == "ERROR fake warning");
    CHECK(r.session->bestMove() == Coord{7, 7});
}

TEST_CASE("cli05_error: an analysis answered only by ERROR ends at the ERROR") {
    Rig r({"--analyze-error"});
    REQUIRE(r.act("analyze h8"));
    CHECK(r.in<SessionState::Analyzing>());
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->lastError() == "ERROR No valid analyze move");
    CHECK_FALSE(r.session->lastResult());
    // The engine is usable again.
    REQUIRE(r.act("go"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove().has_value());
}

TEST_CASE("cli05_refuse: rules the encoder cannot send are refused inline, nothing is sent") {
    Rig        r({});
    const auto refused = r.act("rule renju opening swap1");
    REQUIRE_FALSE(refused);
    CHECK(refused.error().text == "the engine cannot express this request");
    CHECK(r.in<SessionState::Idle>());
    r.pump();
    CHECK(r.lines(LineDirection::Sent).empty());
}

TEST_CASE("cli05_refuse: save, load and quit are left to the shell") {
    Rig r({});
    CHECK(r.act("save x.txt") == Handled::Shell);
    CHECK(r.act("load x.txt") == Handled::Shell);
    CHECK(r.act("quit") == Handled::Shell);
}

TEST_CASE("cli05_cmd: a command without --until needs no reply") {
    Rig r({});
    REQUIRE(r.act("cmd INFO VCTHREAD 2"));
    CHECK(r.in<SessionState::Idle>());
    REQUIRE(r.waitFor([&] { return contains(r.lines(LineDirection::Sent), "INFO VCTHREAD 2"); }));
}

TEST_CASE("cli05_cmd: an Until command ends at its token; a stuck one ends with stop") {
    Rig r({});
    REQUIRE(r.act("cmd ABOUT --until about"));
    CHECK(r.in<SessionState::Busy>());
    REQUIRE(r.waitState<SessionState::Idle>());

    // INFO gets no reply: the command waits until stop cancels it and the nudge answers.
    REQUIRE(r.act("cmd INFO foo 1 --until NEVER"));
    CHECK(r.in<SessionState::Busy>());
    REQUIRE(r.act("stop"));
    CHECK(r.in<SessionState::Stopping>());
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(contains(r.lines(LineDirection::Sent), "ABOUT"));
}

TEST_CASE("cli05_timeout: a silent engine times out into NoAnswer and stays busy") {
    Rig r({"--silent"}, 100ms);
    REQUIRE(r.act("go time=100"));
    REQUIRE(r.waitState<SessionState::NoAnswer>());
    CHECK(r.session->lastError() == "engine did not answer: engine restart");
    CHECK(r.sawError("engine did not answer"));
    const auto again = r.act("go");
    REQUIRE_FALSE(again);
    CHECK(again.error().text == "engine is busy");
    CHECK(r.in<SessionState::NoAnswer>());
    REQUIRE(r.act("engine restart"));
    CHECK(r.in<SessionState::Idle>());
}

TEST_CASE("cli05_timeout: a command forced over a search that times out is never sent") {
    Rig r({"--silent"}, 100ms);
    REQUIRE(r.act("go time=100"));
    REQUIRE(r.act("analyze h8"));
    CHECK(r.session->pendingId().has_value());
    REQUIRE(r.waitFor([&] { return r.sawError("engine did not answer; command not sent"); }));
    CHECK(r.in<SessionState::NoAnswer>());
    CHECK_FALSE(r.session->pendingId());
    CHECK_FALSE(contains(r.lines(LineDirection::Sent), "YXANALZ"));
    CHECK(r.session->lastError() == "engine did not answer: engine restart");
}

TEST_CASE("cli05_death: an engine that exits shows Closed with its exit status") {
    Rig r({"--die-on-search", "3"});
    REQUIRE(r.act("go"));
    REQUIRE(r.waitState<SessionState::Closed>());
    // The adapter's error for the running search follows the close; the state stays Closed.
    REQUIRE(r.waitFor([&] { return r.sawError("engine connection closed"); }));
    CHECK(r.session->state() == SessionState::Variant{SessionState::Closed{CloseReason::Eof, 3}});
    CHECK(r.session->lastError() == "engine closed (end of output), exit status 3: engine restart");

    const auto refused = r.act("go");
    REQUIRE_FALSE(refused);
    CHECK(refused.error().text.starts_with("engine closed"));
    CHECK_FALSE(r.act("raw ABOUT"));
    REQUIRE(r.act("play h8"));  // local board commands still work
    CHECK(r.session->game().record().size() == 1);

    REQUIRE(r.act("engine restart"));
    CHECK(r.in<SessionState::Idle>());
}

TEST_CASE("cli05_restart: restart starts a new generation and drops the old stack's items") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.waitFor([&] { return contains(r.lines(LineDirection::Received), "OK"); }));
    const auto before = r.session->generation();
    REQUIRE(r.act("engine restart"));
    CHECK(r.session->generation() == before + 1);
    CHECK(r.in<SessionState::Idle>());

    // The old stack's close and its "connection closed" error were queued during the restart.
    const std::size_t from = r.log.size();
    r.pump();
    for (std::size_t i = from; i < r.log.size(); ++i) {
        CHECK(gomo::cli::generationOf(r.log[i]) == before + 1);
    }
    CHECK(r.in<SessionState::Idle>());

    REQUIRE(r.act("go time=0"));
    REQUIRE(r.act("stop"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove() == Coord{7, 7});
}

TEST_CASE("cli05_blocking: blocking search() on the stack from the test thread") {
    EventQueue queue;
    auto       stack =
        EngineStack::open(queue, queue.nextGeneration(), fakeOptions({"--replay", kFixture}));
    REQUIRE(stack);
    auto position = Position::create(15, 15);
    REQUIRE(position);
    // The test thread is not the reader thread that delivers the events.
    auto outcome = gomo::search((*stack)->engine(), *position, Limits{.turnTime = 5000ms});
    REQUIRE(outcome);
    CHECK(std::get<BestMoveEvent>(outcome->terminal).coord == Coord{4, 4});
    CHECK(outcome->info.size() >= 4);
    stack->reset();
    // The console still got every line, here the move.
    const auto items = queue.drain();
    CHECK(std::ranges::any_of(items, [](const QueueItem& item) {
        const auto* raw = std::get_if<RawLine>(&item);
        return raw && raw->text == "4,4" && raw->kind == LineKind::BestMove;
    }));
}

TEST_CASE("cli05_encode: a default layout without extensions uses the default encoder") {
    auto position = Position::create(15, 15);
    REQUIRE(position);
    REQUIRE(position->play(Coord{7, 7}));
    const SearchRequest request =
        gomo::test::makeRequest({}, *position, Limits{.turnTime = 1000ms});
    CHECK(gomo::cli::encodeGomocupRequest(request) == gomo::encode::defaultGomocupRequest(request));
}

TEST_CASE("cli05_encode: walls, torus, portals and extensions are sent after START") {
    BoardLayout layout{.torus = true, .blocked = {Coord{0, 0}}, .portals = {{{1, 1}, {2, 2}}}};
    layout.extensions["cross_portal"] = std::int64_t{1};
    auto position                     = Position::create(15, 15, layout);
    REQUIRE(position);
    gomo::Rules rules;
    rules.extensions["caro"] = std::int64_t{8};
    const SearchRequest request{rules, *position, {}};
    const Lines         expected{
        "START 15",      "INFO rule 0",  "INFO caro 8",           "INFO cross_portal 1",
        "INFO WALL 0,0", "INFO TORUS 1", "INFO YXPORTAL 1,1 2,2", "BOARD",
        "0,0,3",         "DONE"};
    CHECK(gomo::cli::encodeGomocupRequest(request) == expected);

    rules.board   = gomo::BoardRule::Renju;
    rules.opening = gomo::OpeningRule::Swap1;
    CHECK(gomo::cli::encodeGomocupRequest(SearchRequest{rules, *position, {}}).error() ==
          gomo::EngineError::Unsupported);
}

TEST_CASE("cli05_encode: YXANALZ sets the position with YXBOARD and lists the candidates") {
    auto position = Position::create(15, 15);
    REQUIRE(position);
    REQUIRE(position->play(Coord{7, 7}));
    const gomo::cli::GomocupProtocol protocol;
    const std::vector<Coord>         candidates{{6, 6}, {8, 8}};
    auto                             command = protocol.analyze(
        gomo::test::makeRequest({}, *position, Limits{.turnTime = 500ms}), candidates);
    REQUIRE(command);
    CHECK(gomo::commandLines(*command) == Lines{"START 15", "INFO rule 0", "INFO timeout_turn 500",
                                                "YXBOARD", "7,7,2", "DONE", "YXANALZ", "6,6", "8,8",
                                                "DONE"});
    const auto& done = std::get<Command::Until>(command->completion).done;
    CHECK(done(MessageEvent{"ERROR No valid analyze move"}));
    CHECK(done(BestMoveEvent{{6, 6}}));
    CHECK_FALSE(done(InfoEvent{}));
    CHECK(gomo::commandLines(protocol.about()) == Lines{"ABOUT"});
}

TEST_CASE("cli05_about: the ABOUT reply becomes a CustomEvent, other lines fall through") {
    const auto event = gomo::cli::parseAboutLine(
        R"a(name="Rapfi", version="0.44 (g++, x)", author="Rapfi developers", country="China")a");
    const auto* about = std::get_if<CustomEvent>(&event);
    REQUIRE(about);
    CHECK(about->tag == "about");
    REQUIRE(about->fields.size() == 4);
    CHECK(about->fields[0].first == "name");
    CHECK(about->fields[0].second == gomo::Value{std::string{"Rapfi"}});
    CHECK(about->fields[1].second == gomo::Value{std::string{"0.44 (g++, x)"}});
    CHECK(std::holds_alternative<UnparsedEvent>(gomo::cli::parseAboutLine("name=\"x")));
    CHECK(std::holds_alternative<UnparsedEvent>(gomo::cli::parseAboutLine("OK")));
    const auto parser = gomo::cli::gomocupLineParser();
    CHECK(std::holds_alternative<BestMoveEvent>(parser("7,7")));
    CHECK(std::holds_alternative<CustomEvent>(parser(R"(name="fake", version="1")")));
}

TEST_CASE("cli05_sink: the Until wrapper marks its end event; after cancel only a move or the "
          "nudge reply ends it") {
    EventQueue  queue;
    RequestSink sink(queue, queue.generation(), 9);
    const auto  isAbout = [](const SearchEvent& e) {
        return std::holds_alternative<CustomEvent>(e);
    };
    auto until = sink.until(
        [](const SearchEvent& e) { return std::holds_alternative<MessageEvent>(e); }, isAbout);
    CHECK_FALSE(until(InfoEvent{}));
    sink.onEvent(InfoEvent{});
    CHECK(until(MessageEvent{"ERROR x"}));
    sink.onEvent(MessageEvent{"ERROR x"});
    sink.cancel();
    CHECK_FALSE(until(MessageEvent{"late"}));
    CHECK_FALSE(until(InfoEvent{}));
    CHECK(until(CustomEvent{.tag = "about"}));
    sink.onEvent(ErrorEvent{"closed"});  // terminal events are always last

    const auto items = queue.drain();
    REQUIRE(items.size() == 3);
    CHECK_FALSE(std::get<EngineEvent>(items[0]).last);
    CHECK(std::get<EngineEvent>(items[1]).last);
    CHECK(std::get<EngineEvent>(items[2]).last);
    CHECK(std::get<EngineEvent>(items[2]).requestId == 9);
}

TEST_CASE("cli15_refused: a refused force leaves the running Until uncancelled; its ERROR still "
          "ends it without a second stop") {
    Rig r(refusingForce(gomocupFactory(fakeOptions({}))), 5000ms);
    REQUIRE(r.act("cmd INFO foo 1 --until NEVER"));
    CHECK(r.in<SessionState::Busy>());
    const auto refused = r.act("cmd ABOUT --until about --force");
    REQUIRE_FALSE(refused);
    CHECK(refused.error().text == "engine is busy");
    CHECK(r.in<SessionState::Busy>());
    // An empty YXANALZ list makes the fake answer `ERROR No valid analyze move`, like Rapfi.
    REQUIRE(r.act("raw YXANALZ"));
    REQUIRE(r.act("raw DONE"));
    REQUIRE(r.waitState<SessionState::Idle>(3s));
    CHECK(r.session->lastError() == "ERROR No valid analyze move");
    // The refused force wrote nothing: no YXSTOP and no nudge.
    const Lines sent = r.lines(LineDirection::Sent);
    CHECK_FALSE(contains(sent, "YXSTOP"));
    CHECK_FALSE(contains(sent, "ABOUT"));
}

// CLI-13: ESC (a CSI that clears the screen), a UTF-8 C1 CSI and a raw 8-bit C1 byte reach the
// status bar only as `\xNN`; the Vietnamese letters around them stay as they are.
TEST_CASE("cli13_about: control bytes in the ABOUT name are escaped in the status bar") {
    Rig r({"--about-name", "Bad\x1B[2J\xC2\x9B"
                           "1m\x9B"
                           "Vi\xE1\xBB\x87t"});
    REQUIRE(r.session->identify());
    REQUIRE(r.waitFor([&] { return !r.session->engineName().empty(); }));
    const std::string expected = "Bad\\x1B[2J\\xC2\\x9B1m\\x9BVi\xE1\xBB\x87t 1.0";
    CHECK(r.session->engineName() == expected);
    const auto view = gomo::cli::makeStatusView(*r.session, "", "", Panel::Board, false);
    CHECK(view.engine == "engine " + expected);
}

TEST_CASE("cli13_about: an engine name longer than the cap is cut off") {
    Rig r({"--about-name", std::string(100, 'a')});
    REQUIRE(r.session->identify());
    REQUIRE(r.waitFor([&] { return !r.session->engineName().empty(); }));
    // 63 letters and the ellipsis: kEngineNameMaxChars characters in all.
    const std::string expected = std::string(63, 'a') + "…";
    CHECK(r.session->engineName() == expected);
    CHECK(gomo::cli::makeStatusView(*r.session, "", "", Panel::Board, false).engine ==
          "engine " + expected);
}

TEST_CASE("cli13_error: control bytes in an ERROR line are escaped in the status bar") {
    Rig r({"--search-error", "--error-text", "bad\x1B]0;title\x07 \xC2\x85 \x9B end"});
    REQUIRE(r.act("go"));
    REQUIRE(r.waitState<SessionState::Idle>());
    const std::string expected = "ERROR bad\\x1B]0;title\\x07 \\xC2\\x85 \\x9B end";
    CHECK(r.session->lastError() == expected);
    CHECK(gomo::cli::makeStatusView(*r.session, "", "", Panel::Board, false).error == expected);
    // What the engine sent is kept as sent in the raw line; only the shown text is escaped.
    CHECK(
        contains(r.lines(LineDirection::Received), "ERROR bad\x1B]0;title\x07 \xC2\x85 \x9B end"));
}

// CLI-17: a pending forced command resets the analysis panel exactly when it would unforced: an
// Until (analysis or `cmd --until`) reports into a fresh panel, a plain command keeps the last one.
TEST_CASE("cli17_keep: a forced plain cmd over a search keeps its report and best line") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.waitFor([&] { return !r.session->shownPv().empty(); }));
    const std::vector<Coord> line = r.session->shownPv();
    REQUIRE(r.act("cmd INFO foo 1 --force"));
    CHECK(r.in<SessionState::Stopping>());
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove() == Coord{7, 7});
    CHECK_FALSE(r.session->analysis().empty());
    CHECK(r.session->lastInfo().has_value());
    CHECK(r.session->analysisCurrent());
    CHECK(r.session->shownPv() == line);
}

TEST_CASE("cli17_keep: the kept report stays tied to the searched position") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.waitFor([&] { return !r.session->shownPv().empty(); }));
    const std::vector<Coord> line = r.session->shownPv();
    REQUIRE(r.act("play a1"));
    REQUIRE(r.act("cmd INFO foo 1 --force"));
    REQUIRE(r.waitState<SessionState::Idle>());
    // The plain command was sent on the new position but reports nothing for it.
    CHECK_FALSE(r.session->analysisCurrent());
    CHECK(r.session->shownPv().empty());
    REQUIRE(r.act("undo"));
    CHECK(r.session->analysisCurrent());
    CHECK(r.session->shownPv() == line);
}

TEST_CASE("cli17_reset: a forced analysis over a search starts from an empty panel") {
    // --analyze-error: the analysis reports nothing, so an empty panel proves the reset.
    Rig r({"--think", "--analyze-error"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.waitFor([&] { return !r.session->analysis().empty(); }));
    REQUIRE(r.act("analyze h8"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove() == Coord{7, 7});
    CHECK(r.session->analysis().empty());
    CHECK_FALSE(r.session->lastInfo());
    CHECK(r.session->analysisEnd() == gomo::cli::AnalysisEnd::NoValidMove);
    CHECK(r.session->analysisCurrent());
}

TEST_CASE("cli17_reset: a forced cmd --until over a search starts from an empty panel") {
    Rig r({"--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.waitFor([&] { return !r.session->analysis().empty(); }));
    REQUIRE(r.act("cmd ABOUT --until about --force"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove() == Coord{7, 7});
    CHECK(r.session->analysis().empty());
    CHECK_FALSE(r.session->lastInfo());
    CHECK(r.session->shownPv().empty());
}
