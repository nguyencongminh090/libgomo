// CLI-16: `engine restart` shows "restarting" in a frame drawn before the blocking restart. Core
// cases check the session's restart mark and the status view; shell cases drive the deferred
// restart the way the FTXUI loop does (key, render, then the posted wake) against the fake engine.
// The test thread plays the UI thread throughout.
#include <doctest.h>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "core/view_models.hpp"
#include "tui/shell.hpp"
#include "wiring/engine_stack.hpp"

using namespace std::chrono_literals;
using ftxui::Event;
using gomo::Coord;
using gomo::cli::EngineFactory;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::LineDirection;
using gomo::cli::Panel;
using gomo::cli::QueueItem;
using gomo::cli::RawLine;
using gomo::cli::Session;
using gomo::cli::SessionState;
using gomo::cli::tui::Shell;

namespace {

using Lines = std::vector<std::string>;

Game game() {
    auto created = Game::create();
    REQUIRE(created);
    return std::move(*created);
}

EngineFactory fakeEngine(std::vector<std::string> args = {}) {
    gomo::cli::EngineStackOptions options;
    options.process.program = GOMO_FAKE_GOMOCUP;
    options.process.args    = std::move(args);
    options.deadline.grace  = 300ms;
    return gomo::cli::gomocupFactory(options);
}

// Appends "build" each time a stack is built, so a test can order builds against frames.
EngineFactory recording(EngineFactory inner, std::vector<std::string>& calls) {
    return [inner = std::move(inner), &calls](EventQueue& queue, gomo::cli::Generation gen) {
        calls.emplace_back("build");
        return inner(queue, gen);
    };
}

// The status bar row of a full-screen render, cells only (snapshot rule of tui_test.cpp).
std::string statusRow(Shell& shell) {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(160), ftxui::Dimension::Fixed(24));
    ftxui::Render(screen, shell.render());
    const int   y = screen.dimy() - 1;
    std::string line;
    for (int x = 0; x < screen.dimx(); ++x) {
        const std::string& c = screen.CellAt(x, y).character;
        line += c.empty() ? " " : c;
    }
    line.erase(line.find_last_not_of(' ') + 1);
    return line;
}

void type(Shell& shell, std::string_view keys) {
    for (char c : keys) shell.onEvent(Event::Character(c));
}

// Drains through the session until `done` holds or 10 s pass.
bool pollUntil(const std::function<void()>& drain, const std::function<bool()>& done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (std::chrono::steady_clock::now() < deadline) {
        drain();
        if (done()) return true;
        std::this_thread::sleep_for(5ms);
    }
    drain();
    return done();
}

std::size_t sentCount(const std::vector<QueueItem>& log) {
    return static_cast<std::size_t>(std::ranges::count_if(log, [](const QueueItem& item) {
        const auto* raw = std::get_if<RawLine>(&item);
        return raw && raw->direction == LineDirection::Sent;
    }));
}

// A session on the fake engine; the test drains it into `log`.
struct SessionRig {
    EventQueue               queue;
    std::vector<QueueItem>   log;
    std::unique_ptr<Session> session;

    explicit SessionRig(std::vector<std::string> args = {}) {
        session = std::make_unique<Session>(game(), queue, fakeEngine(std::move(args)));
        REQUIRE(session->start());
    }
    ~SessionRig() { session.reset(); }  // closes the engine before the queue goes
    SessionRig(const SessionRig&)            = delete;
    SessionRig& operator=(const SessionRig&) = delete;

    void pump() {
        auto items = session->processEvents();
        log.insert(log.end(), items.begin(), items.end());
    }
    bool waitFor(const std::function<bool()>& done) {
        return pollUntil([this] { pump(); }, done);
    }
    std::expected<gomo::cli::Handled, gomo::cli::SessionError> act(std::string_view line) {
        auto action = gomo::cli::parseCommand(line);
        REQUIRE(action);
        return session->handle(*action);
    }
    [[nodiscard]] std::string status() const {
        return makeStatusView(*session, "", "", Panel::Board, false).state;
    }
};

// A named fake engine behind a shell with a wake hook, as main.cpp wires it.
struct ShellRig {
    EventQueue               queue;
    std::vector<std::string> calls;
    std::unique_ptr<Session> session;
    std::unique_ptr<Shell>   shell;
    int                      wakes{0};
    int                      quits{0};

    explicit ShellRig(std::vector<std::string> args = {}) {
        session = std::make_unique<Session>(game(), queue, recording(fakeEngine(args), calls));
        REQUIRE(session->start());
        shell = std::make_unique<Shell>(*session, [this] { ++quits; }, [this] { ++wakes; });
        REQUIRE(session->identify());
        REQUIRE(waitFor([this] {
            return session->engineName() == "fake 1.0" &&
                   std::holds_alternative<SessionState::Idle>(session->state());
        }));
    }
    ~ShellRig() {
        shell.reset();
        session.reset();
    }
    ShellRig(const ShellRig&)            = delete;
    ShellRig& operator=(const ShellRig&) = delete;

    bool waitFor(const std::function<bool()>& done) {
        return pollUntil([this] { shell->drain(); }, done);
    }
    void restartKeys() {
        type(*shell, ":engine restart");
        shell->onEvent(Event::Return);
    }
};

}  // namespace

TEST_CASE("cli16_mark: a requested restart refuses engine actions and nothing is sent") {
    SessionRig r;
    std::this_thread::sleep_for(50ms);  // let the start's own lines settle before the count
    r.pump();
    const auto before = r.session->generation();
    const auto sent   = sentCount(r.log);
    r.session->requestRestart();
    CHECK(r.session->restartRequested());
    for (std::string_view line :
         {"go", "analyze h8", "stop", "cmd ECHO hi", "cmd ABOUT --until x", "raw ABOUT"}) {
        CAPTURE(line);
        const auto refused = r.act(line);
        REQUIRE_FALSE(refused);
        CHECK(refused.error().text == "engine is restarting");
    }
    const auto identified = r.session->identify();
    REQUIRE_FALSE(identified);
    CHECK(identified.error().text == "engine is restarting");
    REQUIRE(r.act("play h8"));  // board actions still work
    CHECK(r.session->game().record().size() == 1);
    std::this_thread::sleep_for(50ms);
    r.pump();
    CHECK(sentCount(r.log) == sent);
    CHECK(r.session->generation() == before);

    REQUIRE(r.session->restart());
    CHECK_FALSE(r.session->restartRequested());
    CHECK(r.session->generation() == before + 1);
    REQUIRE(r.act("go"));
    CHECK(r.waitFor([&] { return r.session->bestMove().has_value(); }));
}

TEST_CASE("cli16_mark: cancelRestart drops the mark; handle(EngineRestart) restarts at once") {
    SessionRig r;
    const auto before = r.session->generation();
    r.session->requestRestart();
    r.session->cancelRestart();
    CHECK_FALSE(r.session->restartRequested());
    CHECK(r.session->generation() == before);
    REQUIRE(r.act("raw ABOUT"));

    r.session->requestRestart();
    REQUIRE(r.act("engine restart"));  // existing callers keep the synchronous restart
    CHECK_FALSE(r.session->restartRequested());
    CHECK(r.session->generation() == before + 1);
    CHECK(std::holds_alternative<SessionState::Idle>(r.session->state()));
}

TEST_CASE("cli16_mark: old-generation events drained after the mark still end the search") {
    SessionRig r;
    REQUIRE(r.act("go"));
    REQUIRE(std::holds_alternative<SessionState::Searching>(r.session->state()));
    r.session->requestRestart();  // nothing drained yet: the move arrives after the mark
    REQUIRE(r.waitFor([&] { return r.session->bestMove().has_value(); }));
    CHECK(std::holds_alternative<SessionState::Idle>(r.session->state()));
    CHECK(r.status() == "restarting");
    const auto before = r.session->generation();
    REQUIRE(r.session->restart());
    CHECK(r.session->generation() == before + 1);
    CHECK(r.status() == "idle");
}

TEST_CASE("cli16_mark: an old engine that closes after the mark leaves it restarting") {
    SessionRig r({"--die-on-search", "3"});
    REQUIRE(r.act("go"));
    r.session->requestRestart();
    REQUIRE(r.waitFor(
        [&] { return std::holds_alternative<SessionState::Closed>(r.session->state()); }));
    CHECK(r.session->restartRequested());
    const auto view = makeStatusView(*r.session, "", "", Panel::Board, false);
    CHECK(view.state == "restarting");
    CHECK_FALSE(view.down);
    REQUIRE(r.session->restart());
    CHECK(std::holds_alternative<SessionState::Idle>(r.session->state()));
    CHECK_FALSE(r.session->lastError());
}

TEST_CASE("cli16_status: the bar reads restarting, not down; a failed restart clears it") {
    EventQueue queue;
    Session    session(game(), queue, EngineFactory{});
    (void)session.start();
    auto view = makeStatusView(session, "", "", Panel::Board, false);
    CHECK(view.state == "closed");
    CHECK(view.down);
    session.requestRestart();
    view = makeStatusView(session, "", "", Panel::Board, false);
    CHECK(view.state == "restarting");
    CHECK_FALSE(view.down);
    CHECK_FALSE(session.restart());  // no engine configured
    CHECK_FALSE(session.restartRequested());
    CHECK(makeStatusView(session, "", "", Panel::Board, false).state == "closed");
}

TEST_CASE("cli16_order: the restarting frame is drawn before the blocking restart, then the "
          "new generation's status") {
    ShellRig   r;
    Shell&     shell  = *r.shell;
    const auto before = r.session->generation();
    REQUIRE(r.calls == std::vector<std::string>{"build"});

    r.restartKeys();
    CHECK(r.session->generation() == before);  // only marked: nothing blocked yet
    CHECK(r.wakes == 0);
    const std::string frame = statusRow(shell);
    CHECK(frame.starts_with("engine fake 1.0: restarting | 15x15"));
    r.calls.emplace_back("frame");
    CHECK(r.wakes == 1);  // the render posted the wake
    CHECK(statusRow(shell).starts_with("engine fake 1.0: restarting"));
    CHECK(r.wakes == 1);  // once per restart, however often it renders
    CHECK(r.session->generation() == before);

    CHECK(shell.onEvent(Event::Custom));  // the wake: now the blocking restart runs
    CHECK(r.calls == std::vector<std::string>{"build", "frame", "build"});
    CHECK(r.session->generation() == before + 1);
    CHECK_FALSE(r.session->restartRequested());
    CHECK(statusRow(shell).starts_with("engine: busy | 15x15"));  // ABOUT to the new engine
    CHECK(r.waitFor([&] { return r.session->engineName() == "fake 1.0"; }));
    CHECK(r.waitFor([&] { return statusRow(shell).starts_with("engine fake 1.0: idle"); }));
    CHECK(r.wakes == 1);
}

TEST_CASE("cli16_merge: a second engine restart before the frame is the same restart") {
    ShellRig   r;
    Shell&     shell  = *r.shell;
    const auto before = r.session->generation();
    r.restartKeys();
    r.restartKeys();
    shell.dispatch(gomo::cli::EngineRestart{});
    (void)statusRow(shell);
    CHECK(r.wakes == 1);
    CHECK(shell.onEvent(Event::Custom));
    CHECK(r.session->generation() == before + 1);
    CHECK(r.calls == std::vector<std::string>{"build", "build"});
    CHECK(shell.onEvent(Event::Custom));  // a stray wake later restarts nothing
    CHECK(r.calls.size() == 2);
}

TEST_CASE("cli16_quit: a quit before the restart ran cancels it; the late wake does nothing") {
    ShellRig   r;
    Shell&     shell  = *r.shell;
    const auto before = r.session->generation();
    SUBCASE("q") {
        r.restartKeys();
        CHECK(shell.onEvent(Event::Character('q')));
    }
    SUBCASE("Ctrl-C") {
        r.restartKeys();
        CHECK(shell.onEvent(Event::CtrlC));
    }
    SUBCASE(":quit") {
        r.restartKeys();
        type(shell, ":quit");
        CHECK(shell.onEvent(Event::Return));
    }
    CHECK(r.quits == 1);
    CHECK_FALSE(r.session->restartRequested());
    CHECK(statusRow(shell).starts_with("engine fake 1.0: idle"));
    CHECK(r.wakes == 0);
    // FTXUI runs queued events after the exit closure: a wake arriving now restarts nothing.
    CHECK(shell.onEvent(Event::Custom));
    CHECK(r.session->generation() == before);
    CHECK(r.calls.size() == 1);
}

TEST_CASE("cli16_keys: engine keys between the mark and the restart are refused, board keys "
          "work") {
    ShellRig r;
    Shell&   shell = *r.shell;
    r.restartKeys();
    CHECK(shell.onEvent(Event::Character('g')));
    CHECK(shell.message() == "engine is restarting");
    CHECK(shell.onEvent(Event::Character('s')));
    CHECK(shell.message() == "engine is restarting");
    CHECK(shell.onEvent(Event::Return));  // plays at the board cursor (h8)
    CHECK(r.session->game().record().size() == 1);
    CHECK(r.session->game().record()[0] == Coord{7, 7});
    CHECK(statusRow(shell).find("restarting") != std::string::npos);
    CHECK(shell.onEvent(Event::Custom));
    CHECK(shell.message().empty());
    CHECK(r.calls.size() == 2);
    CHECK(r.session->game().record().size() == 1);  // the game survives the restart
    REQUIRE(
        r.waitFor([&] { return std::holds_alternative<SessionState::Idle>(r.session->state()); }));
    shell.onEvent(Event::Character('g'));  // the new engine searches
    CHECK(shell.message().empty());
    CHECK(r.waitFor([&] { return r.session->bestMove().has_value(); }));
}
