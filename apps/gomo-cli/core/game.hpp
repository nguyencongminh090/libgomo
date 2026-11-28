// The game being analysed (app core layer): board size, layout, rules, the full move record and
// a cursor into it, plus the command-script save format (planning gomo-cli, F1, F4, F5).
// Position has no undo, so every move of the cursor rebuilds the Position by replaying a prefix.
#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "gomo/core/board_layout.hpp"
#include "gomo/core/coord.hpp"
#include "gomo/core/limits.hpp"
#include "gomo/core/position.hpp"
#include "gomo/core/rules.hpp"
#include "gomo/core/value.hpp"

namespace gomo::cli {

/// Why a game change was refused. The game is unchanged whenever one is returned.
struct GameError {
    std::string text{};  ///< One line for the user.

    /// Compares the text.
    bool operator==(const GameError&) const = default;
};

/// Why a script did not load. The game is unchanged whenever one is returned.
struct LoadError {
    int         line{};  ///< 1-based line of the script that failed.
    std::string text{};  ///< One line for the user, without the line number.

    /// Compares line and text.
    bool operator==(const LoadError&) const = default;
};

/// Returns a short user message for `error` (e.g. "cell is blocked").
[[nodiscard]] std::string_view describe(PositionError error) noexcept;

/// Returns a short user message for `error`.
[[nodiscard]] std::string_view describe(RulesError error) noexcept;

/// Returns the rules in command words for the status bar: `freestyle`, `renju, opening swap2`,
/// `standard, maxmoves 100` (a free opening and no move limit are left out).
[[nodiscard]] std::string describeRules(const Rules& rules);

/// The game record and the position at its cursor. The record outlives undo: moves past the
/// cursor are the redo tail until a new move truncates them. Every change validates first and
/// leaves the game unchanged on error. Not thread-safe; the UI thread owns it.
class Game {
  public:
    /// Creates an empty game. Errors: a bad size or a layout cell off the board (PositionError
    /// text), or rules that fail validate() (RulesError text).
    [[nodiscard]] static std::expected<Game, GameError> create(BoardSize   size   = {},
                                                               Rules       rules  = {},
                                                               BoardLayout layout = {});

    /// Board size.
    [[nodiscard]] BoardSize size() const noexcept { return size_; }
    /// Current rules, including extension entries.
    [[nodiscard]] const Rules& rules() const noexcept { return rules_; }
    /// Current layout, including extension entries.
    [[nodiscard]] const BoardLayout& layout() const noexcept { return position_.layout(); }
    /// Default limits for a search; the session fills them from the startup flags.
    [[nodiscard]] const Limits& limits() const noexcept { return limits_; }
    /// The position after the first ply() moves of the record.
    [[nodiscard]] const Position& position() const noexcept { return position_; }
    /// The whole record, redo tail included. Invalidated by any change to the game.
    [[nodiscard]] std::span<const Coord> record() const noexcept { return record_; }
    /// Number of record moves on the board: 0 is the empty board, record().size() the end.
    [[nodiscard]] int ply() const noexcept { return ply_; }
    /// True when a move is on the board.
    [[nodiscard]] bool canUndo() const noexcept { return ply_ > 0; }
    /// True when the record has moves past the cursor.
    [[nodiscard]] bool canRedo() const noexcept {
        return static_cast<std::size_t>(ply_) < record_.size();
    }

    /// Replaces the default search limits. Not part of the saved script.
    void setLimits(const Limits& limits) { limits_ = limits; }

    /// Plays `coord` for the side to move. After an undo the redo tail is dropped, but only once
    /// the move is accepted. Errors: off the board, blocked or occupied cell.
    [[nodiscard]] std::expected<void, GameError> play(Coord coord);
    /// Resolves `spec` on this board (the letter form counts rows from the bottom) and plays it.
    [[nodiscard]] std::expected<void, GameError> play(const CoordSpec& spec);
    /// Takes back one move, keeping it as redo tail. False when there is none.
    bool undo();
    /// Replays the next move of the record. False when there is none.
    bool redo();
    /// Moves the cursor to `ply` (0..record().size()), keeping the whole record.
    /// Error: `ply` outside that range.
    [[nodiscard]] std::expected<void, GameError> jumpTo(int ply);

    /// Starts an empty game; an empty `size` keeps the current one. Rules, layout and extensions
    /// are kept. Errors: a bad size, or a layout cell that is off the new board.
    [[nodiscard]] std::expected<void, GameError> newGame(std::optional<BoardSize> size = {});
    /// Replaces the rules, extension entries included. Error: rules that fail validate().
    [[nodiscard]] std::expected<void, GameError> setRules(const Rules& rules);
    /// Replaces the layout and replays the whole record on it, redo tail included, so a later
    /// redo cannot land on a new wall. Errors: a cell off the board, or a recorded move on a
    /// blocked cell (naming the move).
    [[nodiscard]] std::expected<void, GameError> setLayout(const BoardLayout& layout);

    /// Applies one board command: play, undo, redo, new, rule, layout, ext. `rule` replaces the
    /// board rule, opening and maxmoves (an omitted option goes back to free / no limit) and
    /// keeps the extensions. A second `layout block` on a cell or `layout portal` on a linked
    /// pair (either order) removes it. Errors: the change's own error, `undo`/`redo` with nothing
    /// to take back, `play best` (the game does not know the engine's move) and any command that
    /// is not a board command.
    [[nodiscard]] std::expected<void, GameError> apply(const Action& action);

    /// Writes the game as a command script that load() turns back into an equal game: size,
    /// rules, layout, extensions, the whole record and the cursor (as trailing `undo` lines).
    /// Limits are not saved. Error: an extension value the command line cannot type (a Move or
    /// a vector).
    [[nodiscard]] std::expected<std::string, GameError> save() const;

    /// Replays `script` on a fresh default game (15x15, default rules, empty layout) and, only if
    /// every line succeeds, replaces this game with it; the limits are kept. Blank lines and lines
    /// starting with `#` are skipped. Allowed commands: play, undo, redo, new, rule, layout, ext.
    /// Errors: a parse error, any other command, or a command the game refuses, with its line.
    [[nodiscard]] std::expected<void, LoadError> load(std::string_view script);

    /// Equal when size, rules, layout, record, cursor and limits match.
    [[nodiscard]] bool operator==(const Game& other) const noexcept;

  private:
    Game(BoardSize size, Rules rules, Position position);

    BoardSize          size_;
    Rules              rules_;
    Limits             limits_{};
    std::vector<Coord> record_{};
    int                ply_{};
    // Always the replay of record_[0, ply_) on size_ and the current layout.
    Position position_;
};

}  // namespace gomo::cli
