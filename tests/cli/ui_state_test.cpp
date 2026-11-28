// CLI-06: core UI state (focus order, board cursor, move list selection), the board overlay
// view-model and the session additions the TUI needs (shown PV, jump).
#include <doctest.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "core/view_models.hpp"
#include "wiring/engine_stack.hpp"

using namespace std::chrono_literals;
using gomo::Candidate;
using gomo::Coord;
using gomo::InfoEvent;
using gomo::cli::BoardCursor;
using gomo::cli::BoardOverlay;
using gomo::cli::BoardSize;
using gomo::cli::CoordSpec;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::Panel;
using gomo::cli::Session;
using gomo::cli::SessionState;

namespace {

Game emptyGame(BoardSize size = {}) {
    auto game = Game::create(size);
    REQUIRE(game);
    return std::move(*game);
}

void act(Session& session, std::string_view line) {
    auto action = gomo::cli::parseCommand(line);
    REQUIRE(action);
    REQUIRE(session.handle(*action));
}

}  // namespace

TEST_CASE("cli06_focus: Tab and Shift-Tab cycle the panel order and wrap") {
    CHECK(gomo::cli::nextPanel(Panel::Board, 1) == Panel::MoveList);
    CHECK(gomo::cli::nextPanel(Panel::MoveList, 1) == Panel::Board);
    CHECK(gomo::cli::nextPanel(Panel::Board, -1) == Panel::MoveList);
    CHECK(gomo::cli::nextPanel(Panel::MoveList, -1) == Panel::Board);
    const Panel one[] = {Panel::MoveList};
    CHECK(gomo::cli::nextPanel(Panel::Board, 1, one) == Panel::MoveList);  // not in the order
    CHECK(gomo::cli::nextPanel(Panel::Board, 1, {}) == Panel::Board);
}

TEST_CASE("cli06_cursor: the cursor starts at the centre, stops at the edges and emits x,y play") {
    BoardCursor cursor(15, 15);
    CHECK(cursor.coord() == Coord{7, 7});  // h8
    cursor.move(-20, 3);
    CHECK(cursor.coord() == Coord{0, 10});
    cursor.move(30, -30);
    CHECK(cursor.coord() == Coord{14, 0});
    CHECK(cursor.play() == gomo::cli::Action{gomo::cli::Play{
                               CoordSpec{.form = CoordSpec::Form::Xy, .column = 14, .row = 0}}});
}

TEST_CASE("cli06_cursor: a smaller board clamps the cursor; Enter plays where it points") {
    BoardCursor cursor(15, 15);
    cursor.move(7, 7);
    cursor.resize(6, 5);
    CHECK(cursor.coord() == Coord{5, 4});

    Game game = emptyGame({6, 5});
    REQUIRE(game.apply(cursor.play()));
    REQUIRE(game.record().size() == 1);
    CHECK(game.record()[0] == Coord{5, 4});
}

TEST_CASE("cli06_selection: the move list selection stays within the empty board and the end") {
    CHECK(gomo::cli::stepSelection(0, -1, 3) == 0);
    CHECK(gomo::cli::stepSelection(2, 1, 3) == 3);
    CHECK(gomo::cli::stepSelection(3, 1, 3) == 3);
    CHECK(gomo::cli::stepSelection(5, 0, 3) == 3);  // the record got shorter
    CHECK(gomo::cli::stepSelection(1, 1, 0) == 0);
}

TEST_CASE("cli06_overlay: the board view carries cursor, best move and PV; off-board cells drop") {
    const Game game = emptyGame({5, 5});
    const auto view = gomo::cli::makeBoardView(
        game, BoardOverlay{.cursor   = Coord{1, 1},
                           .bestMove = Coord{2, 2},
                           .pv       = {Coord{2, 2}, Coord{3, 3}, Coord{9, 9}, Coord{0, 0}}});
    CHECK(view.cursor == Coord{1, 1});
    CHECK(view.bestMove == Coord{2, 2});
    CHECK(view.pv == std::vector<Coord>{{2, 2}, {3, 3}});  // the line ends at the off-board move

    const auto off = gomo::cli::makeBoardView(
        game, BoardOverlay{.cursor = Coord{5, 0}, .bestMove = Coord{-1, 0}});
    CHECK_FALSE(off.cursor);
    CHECK_FALSE(off.bestMove);
    CHECK_FALSE(gomo::cli::makeBoardView(game).cursor);
}

TEST_CASE("cli06_pv: the best line is the report's PV, else the rank-1 candidate's") {
    InfoEvent info;
    CHECK(gomo::cli::principalVariation(info).empty());
    info.candidates = {Candidate{.rank = 2, .principalVariation = {{1, 1}}},
                       Candidate{.rank = 1, .principalVariation = {{2, 2}, {3, 3}}}};
    CHECK(gomo::cli::principalVariation(info) == std::vector<Coord>{{2, 2}, {3, 3}});
    info.candidates[1].rank.reset();
    CHECK(gomo::cli::principalVariation(info) == std::vector<Coord>{{1, 1}});  // none ranked 1
    info.principalVariation = {{4, 4}};
    CHECK(gomo::cli::principalVariation(info) == std::vector<Coord>{{4, 4}});
}

TEST_CASE("cli06_pv: the shown PV survives the summary line and hides on another position") {
    std::mutex                    mutex;
    std::condition_variable       cv;
    std::uint64_t                 wakes = 0;
    EventQueue                    queue{[&] {
        {
            std::scoped_lock lock(mutex);
            ++wakes;
        }
        cv.notify_all();
    }};
    gomo::cli::EngineStackOptions options;
    options.process.program = GOMO_FAKE_GOMOCUP;
    options.process.args    = {"--replay",
                               std::string{GOMO_FIXTURE_DIR} + "/rapfi-normal-partial.txt"};
    Session session(emptyGame(), queue, gomo::cli::gomocupFactory(std::move(options)));
    REQUIRE(session.start());
    CHECK(session.shownPv().empty());

    act(session, "go");
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    for (;;) {
        std::uint64_t seen = 0;
        {
            std::scoped_lock lock(mutex);
            seen = wakes;
        }
        (void)session.processEvents();
        if (std::holds_alternative<SessionState::Idle>(session.state())) break;
        std::unique_lock lock(mutex);
        REQUIRE(cv.wait_until(lock, deadline, [&] { return wakes != seen; }));
    }
    // The fixture's last report (`Speed ... | Time 1ms`) has no PV; the line before it has four.
    REQUIRE(session.lastInfo());
    CHECK(session.lastInfo()->principalVariation.empty());
    CHECK(session.shownPv().size() == 4);

    act(session, "play h8");
    CHECK(session.shownPv().empty());  // stale: the line was for the empty board
    act(session, "undo");
    CHECK(session.shownPv().size() == 4);
}

TEST_CASE("cli06_jump: jumpTo moves the game cursor and keeps the record; a bad ply is refused") {
    EventQueue queue;
    Session    session(emptyGame(), queue, gomo::cli::EngineFactory{});
    act(session, "play h8");
    act(session, "play i9");
    act(session, "play j10");
    REQUIRE(session.jumpTo(1));
    CHECK(session.game().ply() == 1);
    CHECK(session.game().record().size() == 3);
    REQUIRE(session.jumpTo(0));
    CHECK(session.game().position().moves().empty());
    auto bad = session.jumpTo(4);
    REQUIRE_FALSE(bad);
    CHECK_FALSE(bad.error().text.empty());
    CHECK(session.game().ply() == 0);
    REQUIRE(session.lastError());
}
