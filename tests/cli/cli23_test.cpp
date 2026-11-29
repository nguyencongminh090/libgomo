// CLI-23: in-app help overlay (? / :help), Enter to play selected analysis candidate, and basic
// FTXUI mouse clicks (panel focus, board cell, move list row, analysis row).
#include <doctest.h>

#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/to_profile.hpp"
#include "tui/shell.hpp"
#include "wiring/engine_stack.hpp"

using namespace std::chrono_literals;
using ftxui::Event;
using ftxui::Mouse;
using gomo::Coord;
using gomo::cli::BoardSize;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::Panel;
using gomo::cli::Session;
using gomo::cli::SessionState;
using gomo::cli::tui::Shell;

namespace {

Game makeGame(BoardSize size = BoardSize{9, 9}) {
    auto created = Game::create(size);
    REQUIRE(created);
    return std::move(*created);
}

ftxui::Screen draw(ftxui::Element element, int width, int height) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, element);
    return screen;
}

std::vector<std::string> linesOf(const ftxui::Screen& screen) {
    std::vector<std::string> out;
    out.reserve(static_cast<std::size_t>(screen.dimy()));
    for (int y = 0; y < screen.dimy(); ++y) {
        std::string row;
        for (int x = 0; x < screen.dimx(); ++x) row += screen.CellAt(x, y).character;
        out.push_back(std::move(row));
    }
    return out;
}

bool anyLineContains(const std::vector<std::string>& lines, std::string_view needle) {
    for (const auto& line : lines) {
        if (line.contains(needle)) return true;
    }
    return false;
}

Event leftClick(int x, int y) {
    Mouse m;
    m.button = Mouse::Left;
    m.motion = Mouse::Pressed;
    m.x      = x;
    m.y      = y;
    return Event::Mouse("", m);
}

gomo::cli::EngineFactory fakeEngine(std::vector<std::string> args = {}) {
    gomo::cli::EngineStackOptions options;
    options.process.program = GOMO_FAKE_GOMOCUP;
    options.process.args    = std::move(args);
    return gomo::cli::gomocupFactory(std::move(options));
}

bool waitIdle(Session& session) {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline) {
        (void)session.processEvents();
        if (std::holds_alternative<SessionState::Idle>(session.state())) return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

}  // namespace

TEST_CASE("cli23_help_overlay: ? and :help toggle overlay and swallow keys underneath") {
    EventQueue queue;
    Session    session(makeGame(), queue, {});
    session.setExtensions({gomo::cli::legacy_ext::toProfile(
        gomo::cli::legacy_ext::ExtCommandDef{.name = "vcn", .head = "YXVCN"})});
    int   quits = 0;
    Shell shell(session, [&quits] { ++quits; });

    REQUIRE_FALSE(shell.helpOpen());
    CHECK(shell.onEvent(Event::Character('?')));
    CHECK(shell.helpOpen());

    // While open, global keys like 'u', 'm', 'Tab' are swallowed without firing.
    CHECK(shell.onEvent(Event::Character('m')));
    CHECK(shell.showMoveList());
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Board);

    // Overlay renders keybindings, commands, and loaded extension names.
    const auto screen = linesOf(draw(shell.render(120), 120, 32));
    CHECK(anyLineContains(screen, "Keybindings"));
    CHECK(anyLineContains(screen, "Commands"));
    CHECK(anyLineContains(screen, "vcn"));

    // 'q' closes the help overlay instead of quitting the app.
    CHECK(shell.onEvent(Event::Character('q')));
    CHECK_FALSE(shell.helpOpen());
    CHECK(quits == 0);

    // `:help play` opens the overlay with the topic.
    auto parsed = gomo::cli::parseCommand("help play");
    REQUIRE(parsed);
    shell.dispatch(*parsed);
    CHECK(shell.helpOpen());
    const auto topicScreen = linesOf(draw(shell.render(120), 120, 32));
    CHECK(anyLineContains(topicScreen, "Topic: play"));

    CHECK(shell.onEvent(Event::Escape));
    CHECK_FALSE(shell.helpOpen());
}

TEST_CASE("cli23_analysis_enter: Enter on selected analysis candidate plays that move") {
    EventQueue queue;
    Session    session(makeGame(BoardSize{15, 15}), queue, fakeEngine({"--analyze-check"}));
    REQUIRE(session.start());
    auto analyze = gomo::cli::parseCommand("analyze h8 i9");
    REQUIRE(analyze);
    REQUIRE(session.handle(*analyze));
    REQUIRE(waitIdle(session));

    Shell shell(session, [] {});
    CHECK(shell.onEvent(Event::Character('a')));
    REQUIRE(shell.focus() == Panel::Analysis);
    CHECK(shell.onEvent(Event::ArrowDown));
    CHECK(shell.analysisRow() == 0u);

    const auto candidateMove = session.analysis().candidates()[0].move;
    REQUIRE(candidateMove.has_value());
    CHECK(shell.onEvent(Event::Return));
    REQUIRE(session.game().ply() == 1);
    CHECK(session.game().record().back() == *candidateMove);

    // Now the report is for an older position: pressing Enter refuses and does not play.
    CHECK(shell.onEvent(Event::Return));
    CHECK(session.game().ply() == 1);
    CHECK_FALSE(shell.message().empty());
}

TEST_CASE("cli23_mouse: clicking panels focuses them and selects board/move/analysis rows") {
    EventQueue queue;
    Session    session(makeGame(BoardSize{5, 5}), queue, {});
    REQUIRE(session.handle(*gomo::cli::parseCommand("play c3")));
    Shell shell(session, [] {});

    // Render once so reflect() populates the panel boxes.
    const auto screen  = draw(shell.render(120), 120, 24);
    const auto findCol = [&screen](std::string_view prefix) -> int {
        for (int x = 0; x + static_cast<int>(prefix.size()) <= screen.dimx(); ++x) {
            bool ok = true;
            for (std::size_t i = 0; i < prefix.size() && ok; ++i) {
                ok = screen.CellAt(x + static_cast<int>(i), 0).character ==
                     std::string(1, prefix[i]);
            }
            if (ok) return x;
        }
        return -1;
    };

    // Board 5x5: x_min=0, border(1) + label(1) + space(1) = x0=3, y0=2.
    // Click cell (0,0) at (x=4, y=2) -> moves cursor there without playing yet.
    CHECK(shell.onEvent(leftClick(4, 2)));
    CHECK(shell.focus() == Panel::Board);
    CHECK(shell.cursor().coord() == Coord{0, 0});
    CHECK(session.game().ply() == 1);

    // Click cell (0,0) again -> plays at (0,0).
    CHECK(shell.onEvent(leftClick(4, 2)));
    CHECK(session.game().ply() == 2);
    CHECK(session.game().record().back() == Coord{0, 0});

    // Click inside MoveList at row 0 ("start", y=1).
    const int movesX = findCol("Moves");
    REQUIRE(movesX > 0);
    CHECK(shell.onEvent(leftClick(movesX, 1)));
    CHECK(shell.focus() == Panel::MoveList);
    CHECK(shell.selected() == 0);

    // Click inside Console.
    const int consoleX = findCol("Console");
    REQUIRE(consoleX > movesX);
    CHECK(shell.onEvent(leftClick(consoleX, 2)));
    CHECK(shell.focus() == Panel::Console);
}
