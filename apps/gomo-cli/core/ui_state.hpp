// Panel focus, board cursor and move list selection (app core layer, planning gomo-cli F1, F4).
// Plain UI state the TUI keeps between frames; no FTXUI here, so every rule is unit-tested.
#pragma once

#include <span>

#include "core/command_parser.hpp"
#include "gomo/core/coord.hpp"

namespace gomo::cli {

/// A panel that can hold the keyboard focus.
enum class Panel {
    Board,    ///< F1: cursor keys move the cursor, Enter plays.
    MoveList  ///< F4: Up/Down select a ply, Enter jumps to it.
};

/// Tab order of the panels CLI-06 builds. Later panels (console, analysis) extend the order the
/// shell passes to nextPanel().
inline constexpr Panel kPanelOrder[] = {Panel::Board, Panel::MoveList};

/// Returns the panel `step` places after `current` in `order`, wrapping at both ends (Tab is +1,
/// Shift-Tab -1). A `current` missing from `order` gives its first panel; an empty `order`
/// gives `current`.
[[nodiscard]] Panel nextPanel(Panel current, int step, std::span<const Panel> order = kPanelOrder);

/// The board cursor: a cell that always stays on a board of the last given size.
class BoardCursor {
  public:
    /// Puts the cursor at the centre of a `width` x `height` board (h8 on 15x15).
    BoardCursor(int width, int height);

    /// Moves by (dx, dy) cells; stops at the edges (the cursor never wraps, also on a torus).
    void move(int dx, int dy);
    /// Keeps the cell, clamped onto a board of the new size (after `new w h` or a load).
    void resize(int width, int height);
    /// The cell under the cursor, 0-based from the top-left.
    [[nodiscard]] Coord coord() const noexcept { return at_; }
    /// The action Enter emits: play at the cursor in `x,y` form, so no row conversion is needed.
    [[nodiscard]] Action play() const;

  private:
    int   width_;
    int   height_;
    Coord at_;
};

/// Returns the move list selection after moving it by `delta`, clamped to 0..`plies` (0 is the
/// empty board, `plies` the end of the record).
[[nodiscard]] int stepSelection(int selected, int delta, int plies) noexcept;

}  // namespace gomo::cli
