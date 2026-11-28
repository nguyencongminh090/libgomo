// Panel renderers of gomo-cli (TUI layer): view-model in, FTXUI Element out, no state and no
// session access, so snapshot tests render them to a fixed-size Screen.
#pragma once

#include <string>

#include <ftxui/dom/elements.hpp>

#include "core/view_models.hpp"

namespace gomo::cli::tui {

/// Wraps `content` in a titled frame; the focused panel gets a double border and a bold title.
[[nodiscard]] ftxui::Element panelFrame(const std::string& title, ftxui::Element content,
                                        bool focused);

/// Draws the board grid (F1). Each cell is three columns wide: ` . ` empty, ` X ` black,
/// ` O ` white, ` # ` blocked, ` @ ` an empty portal end, `[X]` the last move, ` * ` the best
/// move and `nn ` the PV number on an empty cell (best move over PV number). The cursor cell is
/// inverted. Column labels on top, row labels on the left; a torus adds a hint line below.
[[nodiscard]] ftxui::Element renderBoard(const BoardView& view);

/// The board panel: the grid in a frame titled with the size and the side to move.
[[nodiscard]] ftxui::Element renderBoardPanel(const BoardView& view, bool focused);

/// Draws the move list (F4): row 0 is the empty board, then one row per record move. `>` marks
/// `selected` (inverted when focused) and the redo tail is marked `undone`. The selected row is
/// kept in view when the list is taller than the panel.
[[nodiscard]] ftxui::Element renderMoveList(const MoveListView& view, int selected, bool focused);

/// The move list panel: the list in a frame.
[[nodiscard]] ftxui::Element renderMoveListPanel(const MoveListView& view, int selected,
                                                 bool focused);

}  // namespace gomo::cli::tui
