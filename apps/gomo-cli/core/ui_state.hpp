// Panel focus, board cursor, move list selection and the command line (app core layer, planning
// gomo-cli F1, F4, F5).
// Plain UI state the TUI keeps between frames; no FTXUI here, so every rule is unit-tested.
#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "gomo/core/coord.hpp"

namespace gomo::cli {

/// A panel that can hold the keyboard focus.
enum class Panel {
    Board,     ///< F1: cursor keys move the cursor, Enter plays.
    MoveList,  ///< F4: Up/Down select a ply, Enter jumps to it.
    Console,   ///< F3: filter toggles, pause, scroll back.
    Analysis   ///< F2: Up/Down select a multi-PV row, whose PV the board previews.
};

/// Tab order of the panels CLI-06 builds. Later panels (console, analysis) extend the order the
/// shell passes to nextPanel().
inline constexpr Panel kPanelOrder[] = {Panel::Board, Panel::MoveList};

/// Tab order of the shell: Board -> MoveList -> Console -> Analysis (`a` remains a direct
/// shortcut).
inline constexpr Panel kShellPanelOrder[] = {Panel::Board, Panel::MoveList, Panel::Console,
                                             Panel::Analysis};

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

/// Returns the analysis table selection after moving it by `delta` over `rows` rows: empty when
/// there are no rows; with no selection a step down picks the first row and a step up the last;
/// otherwise clamped to 0..rows-1. `delta` 0 keeps the selection (none stays none), clamped onto
/// a table that shrank.
[[nodiscard]] std::optional<std::size_t> stepRow(std::optional<std::size_t> selected, int delta,
                                                 std::size_t rows) noexcept;

/// The command line's text, UTF-8 cursor, history and completion (F5). It never sends anything:
/// submit() only parses, and the shell dispatches the Action.
class CommandLine {
  public:
    /// Keeps at most `historyLimit` (at least 1) submitted lines, oldest dropped first.
    explicit CommandLine(std::size_t historyLimit = 200);

    /// The text being typed, without the `:`.
    [[nodiscard]] const std::string& text() const noexcept { return text_; }
    /// Byte offset of the editing cursor in text() (always on a UTF-8 code-point boundary).
    [[nodiscard]] std::size_t cursor() const noexcept { return cursor_; }
    /// Inserts typed text at the cursor; clears the error and the completion list.
    void insert(std::string_view typed);
    /// Removes the UTF-8 code point before the cursor (Backspace). False when at column 0.
    bool erase();
    /// Removes the UTF-8 code point at the cursor (Delete). False when at the end of text().
    bool eraseForward();
    /// Removes the word before the cursor (Ctrl-W). False when at column 0.
    bool eraseWord();
    /// Clears the current text buffer (Ctrl-U). False when already empty.
    bool clearLine();
    /// Moves the cursor left by one UTF-8 code point. False when already at 0.
    bool moveLeft();
    /// Moves the cursor right by one UTF-8 code point. False when already at text().size().
    bool moveRight();
    /// Moves the cursor to the start of the line (Home). False when already at 0.
    bool moveHome();
    /// Moves the cursor to the end of the line (End). False when already at text().size().
    bool moveEnd();
    /// Empties the text, the error and the completion list and leaves history browsing.
    void clear();

    /// Shows the previous history line (Up); the line being typed is kept as the newest entry.
    /// False when there is no older line.
    bool previous();
    /// Shows the next history line, then the line that was being typed (Down). False at the end.
    bool next();

    /// Completes the word before the cursor (Tab): for the first word, completes built-in and
    /// `extra` command names; past the first word, completes subcommands and flags (rule, layout,
    /// engine, ext, play, cmd, and extension commands). A unique match is filled in with a space;
    /// several extend to their common prefix and are listed in candidates().
    std::vector<std::string> complete(std::span<const std::string> extra = {});

    /// Parses the text (Enter). On success the line goes to the history (not repeating the last
    /// entry) and the text is cleared. On a parse error the text is kept for fixing and error()
    /// holds the error; nothing else changes. The shell leaves an empty line
    /// unsubmitted. `extensions` are the extension-file command names (parseCommand).
    [[nodiscard]] std::expected<Action, ParseError> submit(
        std::span<const std::string> extensions = {});

    /// The parse error of the last submit(), until the text is edited.
    [[nodiscard]] const std::optional<ParseError>& error() const noexcept { return error_; }
    /// The names the last ambiguous complete() found, until the text is edited.
    [[nodiscard]] const std::vector<std::string>& candidates() const noexcept {
        return candidates_;
    }
    /// Submitted lines, oldest first.
    [[nodiscard]] const std::vector<std::string>& history() const noexcept { return history_; }

  private:
    std::size_t               limit_;
    std::string               text_;
    std::size_t               cursor_{0};  // byte offset into text_, on a UTF-8 boundary
    std::string               draft_;      // the typed line while browsing the history
    std::size_t               browse_{0};  // history index shown; history_.size() = the draft
    std::vector<std::string>  history_;
    std::optional<ParseError> error_;
    std::vector<std::string>  candidates_;
};

}  // namespace gomo::cli
