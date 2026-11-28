// CLI-03: board and move list view-models built from the game.
#include <doctest.h>

#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "core/game.hpp"
#include "core/view_models.hpp"

using gomo::Coord;
using gomo::Side;
using gomo::cli::BoardSize;
using gomo::cli::CellView;
using gomo::cli::Game;

namespace {

Game gameFrom(BoardSize size, std::initializer_list<std::string_view> lines) {
    auto game = Game::create(size);
    REQUIRE(game.has_value());
    for (std::string_view line : lines) {
        CAPTURE(line);
        auto action = gomo::cli::parseCommand(line);
        REQUIRE(action.has_value());
        REQUIRE(game->apply(*action).has_value());
    }
    return *game;
}

}  // namespace

TEST_CASE("cli03_view: the board view shows stones, walls, last move, torus and labels") {
    const Game game =
        gameFrom(BoardSize{5, 4}, {"layout block a1", "layout torus on", "layout portal b2 c3",
                                   "play c2", "play d3", "play e4", "undo"});
    const auto view = gomo::cli::makeBoardView(game);
    CHECK(view.width == 5);
    CHECK(view.height == 4);
    REQUIRE(view.cells.size() == 20);
    CHECK(view.at(Coord{0, 3}) == CellView::Blocked);  // a1
    CHECK(view.at(Coord{2, 2}) == CellView::Black);    // c2
    CHECK(view.at(Coord{3, 1}) == CellView::White);    // d3
    CHECK(view.at(Coord{4, 0}) == CellView::Empty);    // e4 is undone
    CHECK(view.lastMove == Coord{3, 1});
    CHECK(view.sideToMove == Side::Black);
    CHECK(view.torus);
    REQUIRE(view.portals.size() == 1);
    CHECK(view.portals[0] == std::pair{Coord{1, 2}, Coord{2, 1}});
    CHECK(view.columnLabels == std::vector<std::string>{"a", "b", "c", "d", "e"});
    CHECK(view.rowLabels == std::vector<std::string>{"4", "3", "2", "1"});

    int stones = 0;
    for (CellView cell : view.cells) stones += cell == CellView::Black || cell == CellView::White;
    CHECK(stones == 2);
}

TEST_CASE("cli03_view: an empty board has no last move and labels go past z") {
    const Game game = gameFrom(BoardSize{28, 2}, {});
    const auto view = gomo::cli::makeBoardView(game);
    CHECK_FALSE(view.lastMove.has_value());
    CHECK_FALSE(view.torus);
    REQUIRE(view.columnLabels.size() == 28);
    CHECK(view.columnLabels[8] == "i");
    CHECK(view.columnLabels[26] == "aa");
    CHECK(view.columnLabels[27] == "ab");
}

TEST_CASE("cli03_view: the move list holds the record, sides, labels and the redo tail") {
    Game game = gameFrom(BoardSize{15, 15}, {"play h8", "play i9", "play 0,0", "undo"});
    auto view = gomo::cli::makeMoveListView(game);
    CHECK(view.cursor == 2);
    REQUIRE(view.moves.size() == 3);
    CHECK(view.moves[0].ply == 1);
    CHECK(view.moves[0].side == Side::Black);
    CHECK(view.moves[0].label == "h8");
    CHECK_FALSE(view.moves[0].undone);
    CHECK(view.moves[1].side == Side::White);
    CHECK(view.moves[1].label == "i9");
    CHECK(view.moves[2].coord == Coord{0, 0});
    CHECK(view.moves[2].label == "a15");
    CHECK(view.moves[2].undone);

    // Selecting an entry jumps the board there.
    REQUIRE(game.jumpTo(view.moves[0].ply).has_value());
    view = gomo::cli::makeMoveListView(game);
    CHECK(view.cursor == 1);
    CHECK(view.moves[1].undone);
}
