// Plain view-model structs the TUI renders (app core layer, planning gomo-cli "Module layout").
// Built from the Game and the Session on the UI thread; they hold copies, so a panel never reaches
// into the game.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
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
    /// `gomo.cell` notes on the board: the cell and the one character drawn there (the label's
    /// first printable ASCII character, `!` otherwise). Under stones, the best move and the PV.
    std::vector<std::pair<Coord, char>> notes{};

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
    /// Session::standardReports() cell notes; pass them only while analysisCurrent().
    std::vector<CellNote> notes{};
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

/// What a console row is, for its colour and its filter toggle (F3): the LineKind of a raw line,
/// plus Closed for the end of the engine's transport.
enum class ConsoleKind {
    Sent,      ///< `>>` a line written to the engine.
    Info,      ///< `<<` a progress report.
    BestMove,  ///< `<<` a search result (move, swap, pass, resign).
    Message,   ///< `<<` a MESSAGE or ERROR reply.
    Error,     ///< `<<` an error event.
    Unparsed,  ///< `<<` a line no parser understood.
    Custom,    ///< `<<` a line an application parser turned into a CustomEvent (ABOUT).
    Closed     ///< `--` the engine's transport ended.
};

/// Number of ConsoleKind values; the filter toggles are indexed by the kind.
inline constexpr std::size_t kConsoleKinds = 8;

/// Returns the console kind of a raw line's kind.
[[nodiscard]] ConsoleKind consoleKind(LineKind kind) noexcept;

/// Returns the short label of `kind` on the console's filter bar (`>>`, `info`, `best`, ...).
[[nodiscard]] std::string_view consoleKindLabel(ConsoleKind kind) noexcept;

/// One console row: a wire line, or one piece of a line that held a line break.
struct ConsoleRow {
    ConsoleKind kind{ConsoleKind::Unparsed};  ///< Colour and filter.
    std::string text{};  ///< With its `>> `, `<< ` or `-- ` prefix; control characters escaped.
};

/// The console panel's content (F3): the rows to draw, oldest first, ending at the newest row
/// shown (the live end, or where the view was frozen or scrolled to).
struct ConsoleView {
    std::vector<ConsoleRow>         rows{};     ///< Rows that pass the filters, oldest first.
    std::array<bool, kConsoleKinds> shown{};    ///< Filter state per ConsoleKind.
    bool                            paused{};   ///< The view is frozen; new rows are kept.
    std::size_t                     newRows{};  ///< Rows added since the pause (any kind).
    std::size_t                     below{};    ///< Filtered rows below the view (scrolled back).
};

/// The status bar's content (F6). Every field is ready to draw.
struct StatusView {
    std::string engine{};  ///< `engine` or `engine <name version>` once ABOUT answered.
    std::string state{};   ///< `idle`, ..., `closed (end of output), signal 9`, `restarting`.
    bool        down{};    ///< The engine is closed or did not answer (drawn as a warning).
    std::string rules{};   ///< Board size and rules, e.g. `15x15 freestyle`.
    std::string side{};    ///< `black to move` or `white to move`.
    std::string error{};   ///< The last refusal or engine error; empty when none.
    std::string notice{};  ///< The shell's last notice (e.g. `saved game.txt`); empty when none.
    std::string hints{};   ///< Key hints for the focused panel.
};

/// Returns the state text of the status bar: `idle`, `searching`, `analyzing`, `busy`,
/// `stopping`, `no answer` or `closed` with its reason and exit status or signal.
[[nodiscard]] std::string describeState(const SessionState::Variant& state);

/// Returns the key hints for the panel holding the focus, or the command line's when
/// `commandLine` is true.
[[nodiscard]] std::string keyHints(Panel focus, bool commandLine);

/// Builds the status bar from the session. `message` is the shell's last refusal; when empty
/// the session's lastError() is shown. While Session::restartRequested() the state reads
/// `restarting` (not down), whatever the old engine's state.
/// `notice` is the shell's last success message. Control characters in every text are shown
/// escaped (escapeControls()).
[[nodiscard]] StatusView makeStatusView(const Session& session, std::string_view message,
                                        std::string_view notice, Panel focus, bool commandLine);

/// One row of the multi-PV table (F2), ready to draw; `-` stands for a value the engine did not
/// send.
struct AnalysisRow {
    std::string        rank{};      ///< `1`, `2`, ...
    std::string        move{};      ///< Letter form, e.g. `h8`.
    std::string        score{};     ///< formatScore().
    std::string        visits{};    ///< formatCount().
    std::string        winrate{};   ///< Percent with one decimal, e.g. `52.3%`.
    std::string        drawrate{};  ///< Percent with one decimal.
    std::string        pv{};        ///< The line in letter form, moves separated by spaces.
    std::vector<Coord> line{};      ///< The line itself, for the board preview.
};

/// One row of the analysis panel's custom area (F8): a parse rule's latest CustomEvent, ready to
/// draw. Control characters are escaped (escapeControls()).
struct CustomRow {
    std::string tag{};     ///< The rule name.
    std::string fields{};  ///< `key=value` pairs in line order, separated by a space; cells in
                           ///< letter form (`h8`), other values as gomo::format() writes them.
};

/// Most custom rows the analysis panel lists; the rest are counted in AnalysisView::customHidden.
inline constexpr std::size_t kMaxCustomRows = 4;

/// The analysis panel's content (F2): the merged reports of the current or last request.
struct AnalysisView {
    std::string depth{};                ///< Plies, `-` when unknown.
    std::string nodes{};                ///< formatCount(), `-` when unknown.
    std::string nps{};                  ///< Nodes per second (formatCount()), `-` when unknown.
    std::string time{};                 ///< Elapsed, e.g. `1.25s`, `-` when unknown.
    std::string score{};                ///< formatScore() of the best line, `-` when unknown.
    std::string bestLine{};             ///< The best line in letter form; empty when none.
    std::string status{};               ///< Why the analysis ended without a result, or that the
                                        ///< report belongs to another position; empty if neither.
    std::vector<AnalysisRow>   rows{};  ///< The multi-PV table, rank order.
    std::optional<std::size_t> selected{};  ///< The selected row, clamped; empty when none.
    /// The selected row's line when it may be drawn (the report is for the current position);
    /// empty otherwise.
    std::vector<Coord> preview{};
    /// Session::customReports() in first-seen tag order, at most kMaxCustomRows.
    std::vector<CustomRow> custom{};
    std::size_t            customHidden{0};  ///< Tags past kMaxCustomRows, not listed.
    /// `gomo.cell` notes as `h8 label=value` (escaped), in first-seen order, at most
    /// kMaxCustomRows; the rest are counted in notesHidden.
    std::vector<std::string> notes{};
    std::size_t              notesHidden{0};  ///< Notes past kMaxCustomRows, not listed.
    /// `gomo.status` fields as `key=value`, in first-seen order, joined by two spaces; escaped.
    std::string engineStatus{};
    /// `gomo.progress` as `done/total (pct%) text` (or `done text` with no total); escaped.
    std::string progress{};
};

/// Returns a score as the table shows it: an Eval with its sign (`+34`, `-12`, `0`), MateIn as
/// `+M5`, MatedIn as `-M5`, MateUnknown as `+M*` and MatedUnknown as `-M*` (moves, from the side
/// to move's point of view).
[[nodiscard]] std::string formatScore(const Score& score);

/// Returns a count with an SI suffix past four digits: `950`, `9999`, `12.3K`, `4.56M`, `1.20G`.
[[nodiscard]] std::string formatCount(std::int64_t count);

/// Builds the analysis panel from the session's analysis() with row `selected` (clamped onto
/// the table, empty for none). The preview is set only while analysisCurrent(); the custom rows,
/// like the table, are listed either way (the status says when they are of another position).
[[nodiscard]] AnalysisView makeAnalysisView(const Session&             session,
                                            std::optional<std::size_t> selected);

/// Builds the board view of the position at the game's cursor.
[[nodiscard]] BoardView makeBoardView(const Game& game);

/// Builds the board view of the game's position with `overlay` drawn over it; overlay cells off
/// the board are dropped.
[[nodiscard]] BoardView makeBoardView(const Game& game, const BoardOverlay& overlay);

/// Builds the move list view of the game's record.
[[nodiscard]] MoveListView makeMoveListView(const Game& game);

}  // namespace gomo::cli
