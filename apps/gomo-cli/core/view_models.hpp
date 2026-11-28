// Plain view-model structs the TUI renders (app core layer, planning gomo-cli "Module layout").
// Built from the Game on the UI thread; they hold copies, so a panel never reaches into the game.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/game.hpp"
#include "gomo/core/coord.hpp"
#include "gomo/core/side.hpp"

namespace gomo::cli {

/// What one board cell shows.
enum class CellView {
    Empty,   ///< No stone.
    Black,   ///< Black stone.
    White,   ///< White stone.
    Blocked  ///< Wall: no stone can go there.
};

/// The board panel's content (F1): stones, walls, last move and coordinate labels.
struct BoardView {
    int                   width{};     ///< Columns.
    int                   height{};    ///< Rows.
    std::vector<CellView> cells{};     ///< Row-major from the top-left: index y * width + x.
    std::optional<Coord>  lastMove{};  ///< The move at the cursor; empty on an empty board.
    Side                  sideToMove{Side::Black};   ///< Who plays next.
    bool                  torus{};                   ///< Edges wrap; drawn as a hint.
    std::vector<std::pair<Coord, Coord>> portals{};  ///< Linked cell pairs.
    std::vector<std::string> columnLabels{};         ///< Left to right: `a`, `b`, ..., `z`, `aa`.
    std::vector<std::string> rowLabels{};            ///< Top to bottom: `15` ... `1` on 15 rows.
    std::optional<Coord>     cursor{};    ///< The board cursor; empty when no cursor is drawn.
    std::optional<Coord>     bestMove{};  ///< The engine's best move for this position.
    std::vector<Coord>       pv{};  ///< Current principal variation; entry i is drawn as i + 1.

    /// Returns the cell at `c`, which must be on the board.
    [[nodiscard]] CellView at(Coord c) const {
        return cells[static_cast<std::size_t>(c.y) * static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(c.x)];
    }
};

/// What the board draws over the position: UI and engine state the Game does not hold.
struct BoardOverlay {
    std::optional<Coord> cursor{};    ///< The board cursor.
    std::optional<Coord> bestMove{};  ///< Session::bestMove().
    std::vector<Coord>   pv{};        ///< Session::shownPv().
};

/// One row of the move list.
struct MoveEntry {
    int         ply{};              ///< 1-based number of the move in the record.
    Side        side{Side::Black};  ///< Who played it.
    Coord       coord{};            ///< Where.
    std::string label{};            ///< Letter form, e.g. `h8`.
    bool        undone{};           ///< True for the redo tail: past the cursor, not on the board.
};

/// The move list panel's content (F4): the whole record and the cursor.
struct MoveListView {
    std::vector<MoveEntry> moves{};  ///< The record in order, redo tail included.
    int cursor{};  ///< Moves on the board; selecting entry `ply` jumps to Game::jumpTo(ply).
};

/// Builds the board view of the position at the game's cursor.
[[nodiscard]] BoardView makeBoardView(const Game& game);

/// Builds the board view of the game's position with `overlay` drawn over it; overlay cells off
/// the board are dropped.
[[nodiscard]] BoardView makeBoardView(const Game& game, const BoardOverlay& overlay);

/// Builds the move list view of the game's record.
[[nodiscard]] MoveListView makeMoveListView(const Game& game);

}  // namespace gomo::cli
