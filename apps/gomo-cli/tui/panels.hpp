// Panel renderers of gomo-cli (TUI layer): view-model in, FTXUI Element out, no state and no
// session access, so snapshot tests render them to a fixed-size Screen.
#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <ftxui/dom/elements.hpp>

#include "core/command_parser.hpp"
#include "core/view_models.hpp"

namespace gomo::cli::tui {

/// Glyph theme for board rendering.
enum class BoardTheme {
    Ascii,    ///< Plain ASCII (`X`, `O`, `.`). Default for unit-test stability.
    Unicode,  ///< Unicode stones (`●`, `○`), middle-dot grid (`·`), and hoshi (`+`).
};

/// Wraps `content` in a titled frame; the focused panel gets a double border and a bold title.
[[nodiscard]] ftxui::Element panelFrame(const std::string& title, ftxui::Element content,
                                        bool focused);

/// Draws the board grid (F1). Each cell is three columns wide: ` . ` / ` · ` empty (hoshi ` + `
/// on 15x15 and 19x19 in Unicode), ` X ` / ` ● ` black, ` O ` / ` ○ ` white, ` # ` blocked,
/// ` @ ` an empty portal end, `[X]`/`[●]` the last move, ` * ` the best move and `nn ` the PV
/// number on an empty cell (best move over PV number). The cursor cell is inverted. Column labels
/// on top, row labels on the left; a torus adds a hint line below.
[[nodiscard]] ftxui::Element renderBoard(const BoardView& view,
                                         BoardTheme       theme = BoardTheme::Ascii);

/// The board panel: the grid in a frame titled with the size and the side to move.
[[nodiscard]] ftxui::Element renderBoardPanel(const BoardView& view, bool focused,
                                              BoardTheme theme = BoardTheme::Ascii);

/// Draws the move list (F4): row 0 is the empty board, then one row per record move. `>` marks
/// `selected` (inverted when focused) and the redo tail is marked `undone`. The selected row is
/// kept in view when the list is taller than the panel.
[[nodiscard]] ftxui::Element renderMoveList(const MoveListView& view, int selected, bool focused);

/// The move list panel: the list in a frame.
[[nodiscard]] ftxui::Element renderMoveListPanel(const MoveListView& view, int selected,
                                                 bool focused);

/// Returns the foreground colour of console rows of `kind`: `>>` blue, info cyan, best move green,
/// message white, error red, unparsed grey, custom magenta, closed yellow.
[[nodiscard]] ftxui::Color consoleColor(ConsoleKind kind);

/// Draws the console (F3): a filter bar (`1:>> 2:info ...`, hidden kinds dimmed and struck
/// through), then the rows coloured by kind, the last row kept in view.
[[nodiscard]] ftxui::Element renderConsole(const ConsoleView& view);

/// The console panel: the console in a frame titled `Console`, plus `paused, N new` and
/// `N below` while the view is frozen or scrolled back.
[[nodiscard]] ftxui::Element renderConsolePanel(const ConsoleView& view, bool focused);

/// Draws the analysis panel body (F2): a summary row (`depth`, `nodes`, `nps`, `time`, `score`),
/// the best line, the status in yellow when set, then the multi-PV table (`#`, move, score,
/// visits, win, draw, PV). When `autoHideEmpty` is true and rows are present, empty `visits`,
/// `win`, and `draw` columns (every row `-`) are omitted to give PV more width. `>` marks the
/// selected row (inverted when focused) and keeps it in view; long lines are cut at the panel
/// edge. Under the table, only when there are any, a `custom` header and one `tag  key=value ...`
/// row per parse-rule tag in the console's custom colour, then `+N more` for the tags past the
/// cap.
[[nodiscard]] ftxui::Element renderAnalysis(const AnalysisView& view, bool focused,
                                            bool autoHideEmpty = false);

/// The analysis panel: the body in a frame titled `Analysis`.
[[nodiscard]] ftxui::Element renderAnalysisPanel(const AnalysisView& view, bool focused,
                                                 bool autoHideEmpty = false);

/// Draws the command line (F5) while it is active: `:` and the text with an inverted cursor block
/// at byte offset `cursor` (defaulting to end of line), then a row with a caret under the column
/// of `error` and its text, or the completion candidates.
[[nodiscard]] ftxui::Element renderCommandLine(const std::string&               text,
                                               const std::optional<ParseError>& error,
                                               const std::vector<std::string>&  candidates,
                                               std::size_t cursor = std::string::npos);

/// Draws the one-row status bar (F6): `engine[ name]: state | rules | side | error | notice`
/// (plus `| hints` when `includeHints` is true). State is color-coded (red/bold down, green idle,
/// cyan/bold searching/analyzing, yellow busy/stopping/restarting); errors are red.
[[nodiscard]] ftxui::Element renderStatusBar(const StatusView& view, bool includeHints = true);

/// Draws the dedicated key-hints footer row (dimmed, clipped at the right edge on narrow screens).
[[nodiscard]] ftxui::Element renderFooter(const StatusView& view);

/// Draws the centered in-app help overlay listing keybindings, built-in commands, and any loaded
/// `--ext` commands. When `topic` is non-empty, highlights or filters for that command;
/// `extensionDetail` is its line when `topic` names an extension command (extensionHelp()).
[[nodiscard]] ftxui::Element renderHelpOverlay(std::span<const std::string> extensions      = {},
                                               std::string_view             topic           = {},
                                               std::string_view             extensionDetail = {});

}  // namespace gomo::cli::tui
