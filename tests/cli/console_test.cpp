// CLI-07: the console log, command line and status bar in core, their panels, and the shell's
// command-line routing and file actions. Engine cases run the scripted fake engine through the
// real stack; the test thread plays the UI thread and polls Shell::drain().
#include <doctest.h>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/command_parser.hpp"
#include "core/console.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "core/view_models.hpp"
#include "tui/panels.hpp"
#include "tui/shell.hpp"
#include "wiring/engine_stack.hpp"

using namespace std::chrono_literals;
using ftxui::Event;
using gomo::CloseReason;
using gomo::cli::BoardSize;
using gomo::cli::CommandLine;
using gomo::cli::ConsoleKind;
using gomo::cli::ConsoleLog;
using gomo::cli::ConsoleRow;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::LineDirection;
using gomo::cli::LineKind;
using gomo::cli::Panel;
using gomo::cli::RawLine;
using gomo::cli::Session;
using gomo::cli::SessionState;
using gomo::cli::tui::Shell;

namespace {

using Lines = std::vector<std::string>;

RawLine sent(std::string text) {
    return RawLine{0, LineDirection::Sent, std::move(text), LineKind::Sent};
}

RawLine received(std::string text, LineKind kind) {
    return RawLine{0, LineDirection::Received, std::move(text), kind};
}

Lines rowTexts(const gomo::cli::ConsoleView& view) {
    Lines out;
    for (const ConsoleRow& row : view.rows) out.push_back(row.text);
    return out;
}

ftxui::Screen draw(const ftxui::Element& element, int width, int height) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, element);
    return screen;
}

Lines text(const ftxui::Screen& screen) {
    Lines out;
    for (int y = 0; y < screen.dimy(); ++y) {
        std::string line;
        for (int x = 0; x < screen.dimx(); ++x) {
            const std::string& c = screen.CellAt(x, y).character;
            line += c.empty() ? " " : c;
        }
        line.erase(line.find_last_not_of(' ') + 1);
        out.push_back(std::move(line));
    }
    while (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}

void type(Shell& shell, std::string_view keys) {
    for (char c : keys) shell.onEvent(Event::Character(c));
}

Game game(BoardSize size = {}) {
    auto created = Game::create(size);
    REQUIRE(created);
    return std::move(*created);
}

gomo::cli::EngineFactory fakeEngine(std::vector<std::string> args = {}) {
    gomo::cli::EngineStackOptions options;
    options.process.program = GOMO_FAKE_GOMOCUP;
    options.process.args    = std::move(args);
    options.deadline.grace  = 300ms;
    return gomo::cli::gomocupFactory(options);
}

// Drains on the test thread until `done` holds or 10 s pass.
bool pollUntil(Shell& shell, const std::function<bool()>& done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (std::chrono::steady_clock::now() < deadline) {
        shell.drain();
        if (done()) return true;
        std::this_thread::sleep_for(5ms);
    }
    shell.drain();
    return done();
}

std::size_t countRows(const Shell& shell, ConsoleKind kind) {
    std::size_t n = 0;
    for (const ConsoleRow& row : shell.console().makeView(100'000).rows) n += row.kind == kind;
    return n;
}

bool hasRow(const Shell& shell, std::string_view text) {
    for (const ConsoleRow& row : shell.console().makeView(100'000).rows) {
        if (row.text == text) return true;
    }
    return false;
}

// The fake engine and its shell; the session is destroyed (engine closed) before the queue.
struct EngineRig {
    EventQueue               queue;
    std::unique_ptr<Session> session;
    int                      quits{0};
    std::unique_ptr<Shell>   shell;

    explicit EngineRig(std::vector<std::string> args = {}) {
        session = std::make_unique<Session>(game(), queue, fakeEngine(std::move(args)));
        REQUIRE(session->start());
        shell = std::make_unique<Shell>(*session, [this] { ++quits; });
    }
    ~EngineRig() {
        shell.reset();
        session.reset();
    }
    EngineRig(const EngineRig&)            = delete;
    EngineRig& operator=(const EngineRig&) = delete;
};

}  // namespace

TEST_CASE("cli07_console: raw lines and a close become prefixed rows of their kind") {
    ConsoleLog log;
    log.append(sent("ABOUT"));
    log.append(received("name=\"fake\"", LineKind::Custom));
    log.append(received("MESSAGE depth 3", LineKind::Message));
    log.append(gomo::cli::EngineEvent{});  // an event adds no row: its line is already in
    log.append(gomo::cli::Closed{0, CloseReason::Eof, -9});
    const auto view = log.makeView(10);
    REQUIRE(view.rows.size() == 4);
    CHECK(view.rows[0].kind == ConsoleKind::Sent);
    CHECK(view.rows[1].kind == ConsoleKind::Custom);
    CHECK(view.rows[2].kind == ConsoleKind::Message);
    CHECK(view.rows[3].kind == ConsoleKind::Closed);
    const Lines expected = {">> ABOUT", "<< name=\"fake\"", "<< MESSAGE depth 3",
                            "-- engine closed (end of output), signal 9: engine restart"};
    CHECK(rowTexts(view) == expected);
    CHECK(gomo::cli::consoleKind(LineKind::BestMove) == ConsoleKind::BestMove);
    CHECK(gomo::cli::consoleKind(LineKind::Unparsed) == ConsoleKind::Unparsed);
}

TEST_CASE("cli07_console: every kind is drawn in its own colour") {
    ConsoleLog                    log;
    const std::pair<RawLine, int> lines[] = {
        {sent("BEGIN"), 0},
        {received("MESSAGE 1 2 3", LineKind::Info), 1},
        {received("7,7", LineKind::BestMove), 2},
        {received("MESSAGE hi", LineKind::Message), 3},
        {received("ERROR x", LineKind::Error), 4},
        {received("???", LineKind::Unparsed), 5},
        {received("name=\"x\"", LineKind::Custom), 6},
    };
    for (const auto& [line, kind] : lines) log.append(line);
    log.append(gomo::cli::Closed{0, CloseReason::Requested, 0});
    const auto screen = draw(gomo::cli::tui::renderConsole(log.makeView(20)), 60, 10);
    const auto rows   = text(screen);
    REQUIRE(rows.size() >= 9);
    CHECK(rows[0].starts_with("1:>> 2:info 3:best 4:msg 5:err 6:raw 7:custom 8:closed"));
    CHECK(rows[1].starts_with(">> BEGIN"));
    CHECK(rows[8].starts_with("-- engine closed (closed by request), exit status 0"));
    const ftxui::Color expected[] = {
        ftxui::Color::Blue, ftxui::Color::Cyan,     ftxui::Color::Green,   ftxui::Color::White,
        ftxui::Color::Red,  ftxui::Color::GrayDark, ftxui::Color::Magenta, ftxui::Color::Yellow};
    for (int i = 0; i < 8; ++i) {
        CAPTURE(i);
        CHECK(screen.CellAt(3, 1 + i).foreground_color == expected[i]);
        CHECK(gomo::cli::tui::consoleColor(static_cast<ConsoleKind>(i)) == expected[i]);
    }
}

TEST_CASE("cli07_filter: a hidden kind leaves the view and is struck through on the bar") {
    ConsoleLog log;
    log.append(sent("BOARD"));
    log.append(received("MESSAGE 1", LineKind::Info));
    log.append(received("7,7", LineKind::BestMove));
    log.toggle(ConsoleKind::Info);
    CHECK_FALSE(log.shown(ConsoleKind::Info));
    CHECK(rowTexts(log.makeView(10)) == Lines{">> BOARD", "<< 7,7"});
    log.toggle(ConsoleKind::Sent);
    CHECK(rowTexts(log.makeView(10)) == Lines{"<< 7,7"});
    CHECK(log.size() == 3);  // hidden rows are kept

    const auto screen = draw(gomo::cli::tui::renderConsole(log.makeView(10)), 60, 4);
    CHECK(screen.CellAt(0, 0).strikethrough);  // 1:>> hidden
    CHECK(screen.CellAt(6, 0).dim);            // 2:info hidden
    CHECK_FALSE(screen.CellAt(12, 0).dim);     // 3:best shown

    log.toggle(ConsoleKind::Info);
    log.toggle(ConsoleKind::Sent);
    CHECK(log.makeView(10).rows.size() == 3);
}

TEST_CASE("cli07_filter: digits toggle the filters while the console has the focus") {
    EventQueue queue;
    Session    session(game(), queue, gomo::cli::EngineFactory{});
    Shell      shell(session, [] {});
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.onEvent(Event::Tab));
    REQUIRE(shell.focus() == Panel::Console);
    CHECK(shell.onEvent(Event::Character('2')));
    CHECK_FALSE(shell.console().shown(ConsoleKind::Info));
    CHECK(shell.onEvent(Event::Character('8')));
    CHECK_FALSE(shell.console().shown(ConsoleKind::Closed));
    CHECK(shell.onEvent(Event::Character('2')));
    CHECK(shell.console().shown(ConsoleKind::Info));
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Analysis);
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Board);  // the shell's order wraps after analysis
}

TEST_CASE("cli07_pause: a paused view keeps new rows but does not move") {
    ConsoleLog log;
    log.append(sent("A"));
    log.append(sent("B"));
    log.setPaused(true);
    log.append(sent("C"));
    log.append(sent("D"));
    auto view = log.makeView(10);
    CHECK(view.paused);
    CHECK(view.newRows == 2);
    CHECK(rowTexts(view) == Lines{">> A", ">> B"});
    CHECK(log.size() == 4);

    log.scroll(1);
    view = log.makeView(10);
    CHECK(rowTexts(view) == Lines{">> A"});
    CHECK(view.below == 1);
    log.scroll(5);  // clamped: the oldest row stays in view
    CHECK(rowTexts(log.makeView(10)) == Lines{">> A"});
    log.scroll(-1);
    CHECK(rowTexts(log.makeView(10)) == Lines{">> A", ">> B"});

    log.setPaused(false);
    view = log.makeView(10);
    CHECK_FALSE(view.paused);
    CHECK(view.below == 0);
    CHECK(rowTexts(view) == Lines{">> A", ">> B", ">> C", ">> D"});
    CHECK(rowTexts(log.makeView(2)) == Lines{">> C", ">> D"});

    log.scroll(1);  // scrolling back from the live end pauses first
    CHECK(log.paused());
    CHECK(rowTexts(log.makeView(10)) == Lines{">> A", ">> B", ">> C"});

    const auto title =
        text(draw(gomo::cli::tui::renderConsolePanel(log.makeView(10), true), 60, 8));
    REQUIRE_FALSE(title.empty());
    CHECK(title[0].starts_with("╔ Console, paused, 0 new, 1 below"));
}

TEST_CASE("cli07_pause: rows dropped by the bound while paused do not shift the frozen view") {
    ConsoleLog log(3);
    log.append(sent("1"));
    log.append(sent("2"));
    log.append(sent("3"));
    log.setPaused(true);
    log.append(sent("4"));
    log.append(sent("5"));  // drops 1 and 2
    CHECK(rowTexts(log.makeView(10)) == Lines{">> 3"});
    CHECK(log.makeView(10).newRows == 2);
}

TEST_CASE("cli07_pause: Space pauses and End resumes in the console panel") {
    EventQueue queue;
    Session    session(game(), queue, gomo::cli::EngineFactory{});
    Shell      shell(session, [] {});
    shell.onEvent(Event::TabReverse);
    REQUIRE(shell.focus() == Panel::Analysis);
    shell.onEvent(Event::TabReverse);
    REQUIRE(shell.focus() == Panel::Console);
    CHECK(shell.onEvent(Event::Character(' ')));
    CHECK(shell.console().paused());
    CHECK(shell.onEvent(Event::End));
    CHECK_FALSE(shell.console().paused());
    CHECK(shell.onEvent(Event::PageUp));
    CHECK(shell.console().paused());
}

TEST_CASE("cli07_bound: the history keeps the newest rows up to its capacity") {
    ConsoleLog log(5);
    for (int i = 0; i < 12; ++i) log.append(sent(std::to_string(i)));
    CHECK(log.size() == 5);
    CHECK(log.total() == 12);
    CHECK(rowTexts(log.makeView(100)) == Lines{">> 7", ">> 8", ">> 9", ">> 10", ">> 11"});
    CHECK(ConsoleLog::kDefaultCapacity == 10'000);
    ConsoleLog big;
    for (int i = 0; i < 10'050; ++i) big.append(sent("x"));
    CHECK(big.size() == 10'000);
}

TEST_CASE("cli07_multiline: a refused write with line breaks becomes several escaped rows") {
    ConsoleLog log;
    log.append(sent("BOARD\n1,1,1\r\nDONE\n"));
    log.append(received(std::string{"bell\a tab\t"}, LineKind::Unparsed));
    log.append(sent(""));
    const Lines expected = {">> BOARD", ">> 1,1,1", ">> DONE", "<< bell\\x07 tab\\x09", ">> "};
    CHECK(rowTexts(log.makeView(10)) == expected);
    for (const ConsoleRow& row : log.makeView(10).rows) {
        CHECK(row.text.find_first_of("\r\n\a\t") == std::string::npos);
    }
}

TEST_CASE("cli07_history: Up and Down walk the submitted lines and keep the draft") {
    CommandLine line;
    CHECK_FALSE(line.previous());
    line.insert("undo");
    REQUIRE(line.submit());
    CHECK(line.text().empty());
    line.insert("go time=100");
    REQUIRE(line.submit());
    line.insert("go time=100");
    REQUIRE(line.submit());  // the same line again is stored once
    CHECK(line.history() == Lines{"undo", "go time=100"});

    line.insert("pl");
    CHECK(line.previous());
    CHECK(line.text() == "go time=100");
    CHECK(line.previous());
    CHECK(line.text() == "undo");
    CHECK_FALSE(line.previous());
    CHECK(line.next());
    CHECK(line.text() == "go time=100");
    CHECK(line.next());
    CHECK(line.text() == "pl");  // the draft comes back
    CHECK_FALSE(line.next());

    CommandLine small(2);
    for (const char* cmd : {"undo", "redo", "stop"}) {
        small.insert(cmd);
        REQUIRE(small.submit());
    }
    CHECK(small.history() == Lines{"redo", "stop"});
}

TEST_CASE("cli07_history: a line with a parse error is kept with its error, not stored") {
    CommandLine line;
    line.insert("play zz99x");
    const auto parsed = line.submit();
    REQUIRE_FALSE(parsed);
    CHECK(line.text() == "play zz99x");
    REQUIRE(line.error());
    CHECK(line.error()->column == 6);
    CHECK(line.history().empty());
    CHECK(line.erase());
    CHECK_FALSE(line.error());  // editing clears the error
    CHECK(line.text() == "play zz99");
}

TEST_CASE("cli07_complete: Tab fills a unique name and lists ambiguous ones") {
    CommandLine line;
    line.insert("qu");
    CHECK(line.complete() == Lines{"quit"});
    CHECK(line.text() == "quit ");
    CHECK(line.complete().empty());  // past the first word: left alone

    CommandLine two;
    two.insert("r");
    const auto matches = two.complete();
    CHECK(matches == Lines{"raw", "redo", "rule"});
    CHECK(two.text() == "r");
    CHECK(two.candidates() == matches);

    CommandLine common;
    common.insert("re");
    CHECK(common.complete() == Lines{"redo"});
    CHECK(common.text() == "redo ");

    CommandLine extra;
    extra.insert("ya");
    const std::vector<std::string> ext = {"yxhash", "yank"};
    CHECK(extra.complete(ext) == Lines{"yank"});
    CHECK(extra.text() == "yank ");

    CommandLine shared;
    shared.insert("p");
    shared.complete(std::vector<std::string>{"pondering", "ponder"});
    CHECK(shared.text() == "p");  // play, ponder, pondering share only `p`
    shared.insert("o");
    shared.complete(std::vector<std::string>{"pondering", "ponder"});
    CHECK(shared.text() == "ponder");
    CHECK(shared.candidates() == Lines{"ponder", "pondering"});
}

TEST_CASE("cli07_parse: a parse error is shown inline with its column and sends nothing") {
    EngineRig rig;
    Shell&    shell = *rig.shell;
    shell.drain();
    REQUIRE(rig.session->state() == SessionState::Variant{SessionState::Idle{}});
    const std::size_t before = countRows(shell, ConsoleKind::Sent);

    type(shell, ":foo bar");
    CHECK(shell.onEvent(Event::Return));
    CHECK(shell.commandActive());  // the line stays open for fixing
    REQUIRE(shell.commandLine().error());
    CHECK(shell.commandLine().error()->column == 1);
    shell.onEvent(Event::Escape);
    type(shell, ":go time=abc");
    shell.onEvent(Event::Return);
    REQUIRE(shell.commandLine().error());
    CHECK(shell.commandLine().error()->column == 9);

    // The raw-log decorator records `>>` on the writing thread before the write, so a drain
    // right now would already hold any line the refused commands had sent.
    shell.drain();
    CHECK(countRows(shell, ConsoleKind::Sent) == before);
    CHECK(rig.session->state() == SessionState::Variant{SessionState::Idle{}});

    const Lines screen = text(draw(shell.render(), 100, 30));
    REQUIRE(screen.size() >= 3);
    CHECK(screen[screen.size() - 3] == ":go time=abc");
    CHECK(screen[screen.size() - 2].starts_with("         ^ "));
    CHECK(screen[screen.size() - 2].find("(column 9)") != std::string::npos);

    // Control: the same path with a valid line does send, and the console shows both ways.
    shell.onEvent(Event::Escape);
    type(shell, ":raw ABOUT");
    shell.onEvent(Event::Return);
    CHECK_FALSE(shell.commandActive());
    CHECK(pollUntil(shell, [&] {
        return hasRow(shell, "<< name=\"fake\", version=\"1.0\", "
                             "author=\"libgomo tests\", country=\"none\"");
    }));
    CHECK(hasRow(shell, ">> ABOUT"));
}

TEST_CASE("cli07_route: typed letters go to the command line, not to the single-key bindings") {
    EventQueue queue;
    auto       start = game(BoardSize{9, 9});
    REQUIRE(start.apply(*gomo::cli::parseCommand("play e5")));
    Session session(std::move(start), queue, gomo::cli::EngineFactory{});
    int     quits = 0;
    Shell   shell(session, [&quits] { ++quits; });

    CHECK(shell.onEvent(Event::Character(':')));
    CHECK(shell.commandActive());
    type(shell, "quit");
    shell.onEvent(Event::Character('u'));  // would be undo
    shell.onEvent(Event::Character('g'));  // would be go
    shell.onEvent(Event::Tab);             // completion, not focus
    shell.onEvent(Event::ArrowLeft);       // moves command cursor, not the board cursor
    CHECK(quits == 0);
    CHECK(session.game().ply() == 1);
    CHECK(shell.focus() == Panel::Board);
    CHECK(shell.cursor().coord() == gomo::Coord{4, 4});
    CHECK(shell.commandLine().text() == "quitug");
    shell.onEvent(Event::ArrowRight);
    shell.onEvent(Event::Backspace);
    shell.onEvent(Event::Backspace);
    CHECK(shell.commandLine().text() == "quit");
    CHECK(shell.onEvent(Event::Return));
    CHECK(quits == 1);
    CHECK_FALSE(shell.commandActive());

    // Esc leaves without running; the keys work again afterwards.
    type(shell, ":undo");
    shell.onEvent(Event::Escape);
    CHECK_FALSE(shell.commandActive());
    CHECK(session.game().ply() == 1);
    shell.onEvent(Event::Character('u'));
    CHECK(session.game().ply() == 0);
    type(shell, ":redo");
    shell.onEvent(Event::Return);
    CHECK(session.game().ply() == 1);
    shell.onEvent(Event::Character(':'));
    shell.onEvent(Event::ArrowUp);
    CHECK(shell.commandLine().text() == "redo");
    shell.onEvent(Event::Return);  // an empty or recalled line: recalled `redo` has no redo left
    CHECK_FALSE(shell.message().empty());
    shell.onEvent(Event::Character(':'));
    shell.onEvent(Event::Backspace);  // Backspace on an empty line leaves it
    CHECK_FALSE(shell.commandActive());
    shell.onEvent(Event::Character(':'));
    shell.onEvent(Event::Return);  // an empty line leaves it without an error
    CHECK_FALSE(shell.commandActive());
    shell.onEvent(Event::CtrlC);  // Ctrl-C quits even from the command line
    CHECK(quits == 2);
}

TEST_CASE("cli07_status: the state text of every session state") {
    using gomo::cli::describeState;
    CHECK(describeState(SessionState::Idle{}) == "idle");
    CHECK(describeState(SessionState::Searching{1}) == "searching");
    CHECK(describeState(SessionState::Analyzing{2}) == "analyzing");
    CHECK(describeState(SessionState::Busy{3}) == "busy");
    CHECK(describeState(SessionState::Stopping{4}) == "stopping");
    CHECK(describeState(SessionState::NoAnswer{}) == "no answer");
    CHECK(describeState(SessionState::Closed{}) == "closed");
    CHECK(describeState(SessionState::Closed{CloseReason::Eof, 3}) ==
          "closed (end of output), exit status 3");
    CHECK(describeState(SessionState::Closed{CloseReason::IoError, -9}) ==
          "closed (i/o error), signal 9");
    CHECK(describeState(SessionState::Closed{CloseReason::LineTooLong, std::nullopt}) ==
          "closed (line too long)");
}

TEST_CASE("cli07_status: the bar shows rules, side, errors and hints; down states in red") {
    EventQueue queue;
    auto       start = game(BoardSize{15, 15});
    REQUIRE(start.apply(*gomo::cli::parseCommand("rule renju opening swap2 maxmoves 100")));
    REQUIRE(start.apply(*gomo::cli::parseCommand("play h8")));
    Session session(std::move(start), queue, gomo::cli::EngineFactory{});
    auto    view = gomo::cli::makeStatusView(session, "", "", Panel::Board, false);
    CHECK(view.engine == "engine");
    CHECK(view.state == "closed");
    CHECK(view.down);
    CHECK(view.rules == "15x15 renju, opening swap2, maxmoves 100");
    CHECK(view.side == "white to move");
    CHECK(view.error.empty());
    CHECK(view.hints.find("arrows/hjkl") != std::string::npos);
    CHECK(gomo::cli::makeStatusView(session, "", "", Panel::Console, false)
              .hints.find("1-8 filter") != std::string::npos);
    CHECK(gomo::cli::makeStatusView(session, "", "", Panel::Board, true)
              .hints.starts_with("Enter run, Esc leave"));
    view = gomo::cli::makeStatusView(session, "engine is busy", "saved x", Panel::Board, false);
    CHECK(view.error == "engine is busy");
    CHECK(view.notice == "saved x");

    const gomo::cli::StatusView bar{.engine = "engine fake 1.0",
                                    .state  = "no answer",
                                    .down   = true,
                                    .rules  = "15x15 freestyle",
                                    .side   = "black to move",
                                    .error  = "engine did not answer: engine restart",
                                    .notice = "",
                                    .hints  = "q quit"};
    const auto                  screen = draw(gomo::cli::tui::renderStatusBar(bar), 120, 1);
    CHECK(text(screen) == Lines{"engine fake 1.0: no answer | 15x15 freestyle | black to move | "
                                "engine did not answer: engine restart | q quit"});
    CHECK(screen.CellAt(17, 0).foreground_color == ftxui::Color::Red);  // the state
    CHECK(screen.CellAt(17, 0).bold);
    CHECK(screen.CellAt(0, 0).foreground_color != ftxui::Color::Red);
}

TEST_CASE("cli07_status: an engine that dies shows Closed with its exit status") {
    EngineRig rig({"--die-on-search", "3"});
    Shell&    shell = *rig.shell;
    type(shell, ":go");
    shell.onEvent(Event::Return);
    REQUIRE(pollUntil(
        shell, [&] { return std::holds_alternative<SessionState::Closed>(rig.session->state()); }));
    CHECK(hasRow(shell, "-- engine closed (end of output), exit status 3: engine restart"));
    const Lines screen = text(draw(shell.render(), 160, 24));
    REQUIRE_FALSE(screen.empty());
    CHECK(screen.back().starts_with("engine: closed (end of output), exit status 3 | 15x15"));
    CHECK(screen.back().find("engine restart") != std::string::npos);

    type(shell, ":engine restart");
    shell.onEvent(Event::Return);
    CHECK(pollUntil(shell, [&] { return rig.session->engineName() == "fake 1.0"; }));
    CHECK_FALSE(rig.session->lastError());  // the close text went with the old engine
    CHECK(text(draw(shell.render(), 160, 24)).back().find("closed") == std::string::npos);
}

TEST_CASE("cli07_about: identify sends ABOUT as a busy request and names the engine") {
    EngineRig rig;
    Shell&    shell = *rig.shell;
    CHECK(rig.session->engineName().empty());
    REQUIRE(rig.session->identify());
    CHECK(std::holds_alternative<SessionState::Busy>(rig.session->state()));
    const auto refused = rig.session->handle(gomo::cli::Go{});  // no overlap with a search
    REQUIRE_FALSE(refused);
    CHECK(refused.error().text == "engine is busy");
    CHECK_FALSE(rig.session->identify());  // not twice over a running request

    REQUIRE(pollUntil(shell, [&] { return rig.session->engineName() == "fake 1.0"; }));
    CHECK(pollUntil(
        shell, [&] { return std::holds_alternative<SessionState::Idle>(rig.session->state()); }));
    CHECK(hasRow(shell, ">> ABOUT"));
    CHECK(countRows(shell, ConsoleKind::Custom) == 1);
    const Lines screen = text(draw(shell.render(), 160, 24));
    REQUIRE_FALSE(screen.empty());
    CHECK(screen.back().starts_with("engine fake 1.0: idle | 15x15 freestyle | black to move"));

    // A restart forgets the name; the shell asks again after `engine restart`.
    REQUIRE(rig.session->restart());
    CHECK(rig.session->engineName().empty());
    shell.dispatch(gomo::cli::EngineRestart{});
    CHECK(pollUntil(shell, [&] { return rig.session->engineName() == "fake 1.0"; }));
}

TEST_CASE("cli07_about: the name keeps only the first word of a long version") {
    EventQueue queue;
    Session    session(game(), queue, gomo::cli::EngineFactory{});
    // Rapfi V2 answers `version="0.44.01 (g++ 15.2.0 on Linux SSE41 AVX2 ...)"`.
    gomo::CustomEvent about{.tag = "about"};
    about.fields.emplace_back("name", std::string{"Rapfi"});
    about.fields.emplace_back("version", std::string{"0.44.01 (g++ 15.2.0 on Linux AVX2)"});
    queue.push(gomo::cli::EngineEvent{queue.generation(), 0, about});
    (void)session.processEvents();
    CHECK(session.engineName() == "Rapfi 0.44.01");
}

TEST_CASE("cli07_save: save writes the game script and load replays it") {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("gomo_cli07_" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir);
    const auto file = (dir / "game.txt").string();

    EventQueue queue;
    Session    session(game(), queue, gomo::cli::EngineFactory{});
    Shell      shell(session, [] {});
    type(shell, ":play h8");
    shell.onEvent(Event::Return);
    type(shell, ":play i9");
    shell.onEvent(Event::Return);
    type(shell, ":save " + file);
    shell.onEvent(Event::Return);
    CHECK(shell.message().empty());
    CHECK(shell.notice() == "saved " + file);
    std::ifstream     in(file);
    const std::string script{std::istreambuf_iterator<char>{in}, {}};
    CHECK(script == *session.game().save());

    type(shell, ":new");
    shell.onEvent(Event::Return);
    REQUIRE(session.game().record().empty());
    type(shell, ":load " + file);
    shell.onEvent(Event::Return);
    CHECK(shell.notice() == "loaded " + file);
    CHECK(session.game().record().size() == 2);
    CHECK(shell.selected() == 2);

    {
        std::ofstream bad(dir / "bad.txt");
        bad << "play h8\ngo\n";
    }
    type(shell, ":load " + (dir / "bad.txt").string());
    shell.onEvent(Event::Return);
    CHECK(shell.message().starts_with("load: line 2: "));
    CHECK(session.game().record().size() == 2);  // unchanged
    type(shell, ":load " + (dir / "missing.txt").string());
    shell.onEvent(Event::Return);
    CHECK(shell.message().starts_with("load: cannot read "));
    type(shell, ":save " + (dir / "no" / "such" / "dir.txt").string());
    shell.onEvent(Event::Return);
    CHECK(shell.message().starts_with("save: cannot write "));
    std::filesystem::remove_all(dir);
}

TEST_CASE("cli07_layout: the console sits beside the move list; the command line above the bar") {
    EventQueue queue;
    Session    session(game(BoardSize{5, 5}), queue, gomo::cli::EngineFactory{});
    Shell      shell(session, [] {});
    Lines      lines = text(draw(shell.render(), 100, 12));
    REQUIRE(lines.size() >= 10);
    CHECK(lines[0].find("╭ Console ") != std::string::npos);
    CHECK(lines[1].find("1:>> 2:info") != std::string::npos);
    CHECK(lines.back().starts_with("engine: closed"));

    type(shell, ":r");
    shell.onEvent(Event::Tab);
    lines = text(draw(shell.render(), 100, 12));
    REQUIRE(lines.size() >= 3);
    CHECK(lines[lines.size() - 3] == ":r");
    CHECK(lines[lines.size() - 2] == " raw  redo  rule");
    CHECK(lines.back().find("Enter run, Esc leave") != std::string::npos);
}
