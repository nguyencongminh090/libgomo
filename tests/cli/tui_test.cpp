// CLI-06: snapshot tests of the TUI panels (view-model in, characters out) and the shell's key
// mapping. Panels render to a fixed-size FTXUI Screen; the snapshot is the cell characters, row
// by row with trailing spaces cut, so styles (checked separately) never make it brittle.
#include <doctest.h>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "core/view_models.hpp"
#include "tui/panels.hpp"
#include "tui/shell.hpp"

using ftxui::Event;
using gomo::Coord;
using gomo::cli::BoardOverlay;
using gomo::cli::BoardSize;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::Panel;
using gomo::cli::Session;

namespace {

using Lines = std::vector<std::string>;

Game gameFrom(BoardSize size, std::initializer_list<std::string_view> lines) {
    auto game = Game::create(size);
    REQUIRE(game);
    for (std::string_view line : lines) {
        CAPTURE(line);
        auto action = gomo::cli::parseCommand(line);
        REQUIRE(action);
        REQUIRE(game->apply(*action));
    }
    return std::move(*game);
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

Lines snapshot(const ftxui::Element& element, int width, int height) {
    return text(draw(element, width, height));
}

}  // namespace

TEST_CASE("cli06_board: stones, walls, last move, labels and the torus hint") {
    const Game game =
        gameFrom(BoardSize{5, 4}, {"layout block a1", "layout torus on", "play c2", "play d3"});
    const Lines expected = {
        "   a  b  c  d  e", "4  .  .  .  .  .", "3  .  .  . [O] .",
        "2  .  .  X  .  .", "1  #  .  .  .  .", "  ~ torus: edges wrap ~",
    };
    CHECK(snapshot(gomo::cli::tui::renderBoard(gomo::cli::makeBoardView(game)), 30, 8) == expected);
}

TEST_CASE("cli06_board: labels go past z and row labels widen on a tall board") {
    const Game  game = gameFrom(BoardSize{28, 10}, {"play aa10", "play a1"});
    const Lines lines =
        snapshot(gomo::cli::tui::renderBoard(gomo::cli::makeBoardView(game)), 90, 12);
    REQUIRE(lines.size() == 11);
    CHECK(lines[0].ends_with(" y  z aa ab"));
    CHECK(lines[1].starts_with("10  .  ."));
    CHECK(lines[1].ends_with(" .  X  ."));  // aa10: column 27 of 28; a1 is the last move
    CHECK(lines[10] == " 1 [O] .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  "
                       ".  .  .  .  .");
}

TEST_CASE("cli06_board: portals are marked and listed") {
    const Game  game = gameFrom(BoardSize{4, 3}, {"layout portal a1 d3"});
    const Lines lines =
        snapshot(gomo::cli::tui::renderBoard(gomo::cli::makeBoardView(game)), 30, 6);
    const Lines expected = {
        "   a  b  c  d", "3  .  .  .  @", "2  .  .  .  .", "1  @  .  .  .", "  portals: a1-d3",
    };
    CHECK(lines == expected);
}

TEST_CASE("cli06_marks: best move, numbered PV and the inverted cursor") {
    const Game game = gameFrom(BoardSize{5, 3}, {"play a1"});
    const auto view = gomo::cli::makeBoardView(
        game, BoardOverlay{.cursor   = Coord{4, 0},
                           .bestMove = Coord{1, 1},
                           .pv       = {Coord{1, 1}, Coord{2, 1}, Coord{3, 0}, Coord{0, 2}}});
    const auto  screen   = draw(gomo::cli::tui::renderBoard(view), 20, 5);
    const Lines expected = {
        "   a  b  c  d  e",
        "3  .  .  .  3  .",
        "2  .  *  2  .  .",
        "1 [X] .  .  .  .",
    };
    // Best move over PV number 1; a PV move on a stone (stale) shows the stone.
    CHECK(text(screen) == expected);
    // The cursor (e3) is drawn inverted, its neighbour is not.
    CHECK(screen.CellAt(14, 1).inverted);
    CHECK(screen.CellAt(15, 1).inverted);
    CHECK_FALSE(screen.CellAt(11, 1).inverted);
}

TEST_CASE("cli06_marks: PV numbers past 9 take two columns") {
    const Game         game = gameFrom(BoardSize{12, 1}, {});
    std::vector<Coord> pv;
    for (int x = 0; x < 12; ++x) pv.push_back(Coord{x, 0});
    const auto view  = gomo::cli::makeBoardView(game, BoardOverlay{.pv = pv});
    const auto lines = snapshot(gomo::cli::tui::renderBoard(view), 45, 3);
    REQUIRE(lines.size() == 2);
    CHECK(lines[1] == "1  1  2  3  4  5  6  7  8  9 10 11 12");
}

TEST_CASE("cli06_frame: the focused panel has a double border and the others a rounded one") {
    const Game  game  = gameFrom(BoardSize{3, 2}, {});
    const auto  view  = gomo::cli::makeBoardView(game);
    const Lines focus = snapshot(gomo::cli::tui::renderBoardPanel(view, true), 40, 6);
    const Lines plain = snapshot(gomo::cli::tui::renderBoardPanel(view, false), 40, 6);
    REQUIRE_FALSE(focus.empty());
    REQUIRE_FALSE(plain.empty());
    CHECK(focus[0].starts_with("╔ Board 3x2, black (X) to move ═"));
    CHECK(focus.back().starts_with("╚═"));
    CHECK(plain[0].starts_with("╭ Board 3x2, black (X) to move ─"));
    CHECK(plain.back().starts_with("╰─"));
    CHECK(focus[2] == "║2  .  .  .                            ║");
}

TEST_CASE("cli06_movelist: rows, selection marker and the undone tail") {
    const Game  game     = gameFrom(BoardSize{15, 15}, {"play h8", "play i9", "play j10", "undo"});
    const auto  view     = gomo::cli::makeMoveListView(game);
    const auto  screen   = draw(gomo::cli::tui::renderMoveList(view, 1, true), 22, 6);
    const Lines expected = {
        "   0 start",
        ">  1 X h8",
        "   2 O i9",
        "   3 X j10  undone",
    };
    // The scroll indicator takes the last column; cut it before comparing.
    Lines lines = text(screen);
    for (auto& line : lines) {
        if (line.size() > 21) line.resize(21);
        line.erase(line.find_last_not_of(' ') + 1);
    }
    CHECK(lines == expected);
    CHECK(screen.CellAt(0, 1).inverted);  // focused: the selection is inverted
    CHECK_FALSE(screen.CellAt(0, 2).inverted);
    CHECK(screen.CellAt(0, 3).dim);  // the redo tail is dimmed

    const auto unfocused = draw(gomo::cli::tui::renderMoveList(view, 1, false), 22, 6);
    CHECK_FALSE(unfocused.CellAt(0, 1).inverted);
    CHECK(text(unfocused)[1].starts_with(">  1 X h8"));
}

TEST_CASE("cli06_movelist: a long record scrolls to keep the selection in view") {
    Game game = gameFrom(BoardSize{15, 15}, {});
    for (int x = 0; x < 15; ++x) { REQUIRE(game.play(Coord{x, 0})); }
    const auto  view  = gomo::cli::makeMoveListView(game);
    const Lines lines = snapshot(gomo::cli::tui::renderMoveList(view, 15, true), 22, 5);
    REQUIRE(lines.size() == 5);
    CHECK(lines.front().starts_with("  11 X k15"));
    CHECK(lines.back().starts_with("> 15 X o15"));
}

TEST_CASE("cli06_keys: the shell maps board, move list and quit keys to actions") {
    EventQueue queue;
    Session    session(gameFrom(BoardSize{15, 15}, {}), queue, gomo::cli::EngineFactory{});
    int        quits = 0;
    gomo::cli::tui::Shell shell(session, [&quits] { ++quits; });

    CHECK(shell.focus() == Panel::Board);
    CHECK(shell.cursor().coord() == Coord{7, 7});
    CHECK(shell.onEvent(Event::Character('h')));
    CHECK(shell.onEvent(Event::ArrowUp));
    CHECK(shell.cursor().coord() == Coord{6, 6});
    CHECK(shell.onEvent(Event::Return));  // g9
    CHECK(shell.onEvent(Event::Character('l')));
    CHECK(shell.onEvent(Event::Character('j')));
    CHECK(shell.onEvent(Event::Return));  // h8
    CHECK(shell.onEvent(Event::Return));  // occupied: refused, shown on the status line
    CHECK_FALSE(shell.message().empty());
    REQUIRE(session.game().record().size() == 2);
    CHECK(session.game().record()[0] == Coord{6, 6});
    CHECK(session.game().record()[1] == Coord{7, 7});
    CHECK(shell.selected() == 2);

    CHECK(shell.onEvent(Event::Character('u')));
    CHECK(session.game().ply() == 1);
    CHECK(shell.message().empty());
    CHECK(shell.onEvent(Event::Character('r')));
    CHECK(session.game().ply() == 2);
    CHECK(shell.onEvent(Event::Character('p')));  // no best move: refused, nothing played
    CHECK(session.game().record().size() == 2);
    CHECK_FALSE(shell.message().empty());

    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::MoveList);
    CHECK(shell.onEvent(Event::ArrowUp));
    CHECK(shell.onEvent(Event::ArrowUp));
    CHECK(shell.onEvent(Event::ArrowUp));  // clamped at the empty board
    CHECK(shell.selected() == 0);
    CHECK(shell.onEvent(Event::ArrowDown));
    CHECK(shell.onEvent(Event::Return));
    CHECK(session.game().ply() == 1);
    CHECK(session.game().record().size() == 2);
    CHECK(shell.cursor().coord() == Coord{7, 7});  // move list keys leave the cursor alone
    CHECK(shell.onEvent(Event::TabReverse));
    CHECK(shell.focus() == Panel::Board);

    CHECK_FALSE(shell.onEvent(Event::Character('z')));
    CHECK(shell.onEvent(Event::Custom));
    CHECK(quits == 0);
    CHECK(shell.onEvent(Event::Character('q')));
    CHECK(shell.onEvent(Event::CtrlC));
    CHECK(quits == 2);
}

TEST_CASE("cli06_keys: the whole screen shows both panels, the focus and the status line") {
    EventQueue queue;
    Session    session(gameFrom(BoardSize{5, 5}, {"play c3"}), queue, gomo::cli::EngineFactory{});
    gomo::cli::tui::Shell shell(session, [] {});
    const Lines           lines = snapshot(shell.render(), 80, 12);
    REQUIRE(lines.size() >= 10);
    CHECK(lines[0].starts_with("╔ Board 5x5, white (O) to move"));
    CHECK(lines[0].find("╭ Moves ") != std::string::npos);
    CHECK(lines[4].find("[X]") != std::string::npos);
    CHECK(lines.back().starts_with("engine: closed"));
    REQUIRE(shell.onEvent(Event::Tab));
    const Lines moved = snapshot(shell.render(), 80, 12);
    CHECK(moved[0].starts_with("╭ Board"));
    CHECK(moved[0].find("╔ Moves ") != std::string::npos);
}
