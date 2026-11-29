// Command-line parser (app core layer): one line of text -> a typed Action or a ParseError.
// Pure: no engine, no session state. Grammar: planning gomo-cli, feature F5 and "Extension file".
#pragma once

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/coord_notation.hpp"
#include "core/tokenizer.hpp"
#include "gomo/core/limits.hpp"
#include "gomo/core/rules.hpp"
#include "gomo/core/value.hpp"

namespace gomo::cli {

/// Board size in cells.
struct BoardSize {
    int width{15};   ///< Columns, 1..Position::kMaxSide.
    int height{15};  ///< Rows, 1..Position::kMaxSide.

    /// Compares width and height.
    bool operator==(const BoardSize&) const = default;
};

/// `play <coord>`: place a stone for the side to move.
struct Play {
    CoordSpec at{};  ///< Where; resolved and checked against the board by the game.

    /// Compares the coordinate.
    bool operator==(const Play&) const = default;
};

/// `play best`: play the best move the last search showed.
struct PlayBest {
    /// Always equal.
    bool operator==(const PlayBest&) const = default;
};

/// `undo`: take back one move.
struct Undo {
    /// Always equal.
    bool operator==(const Undo&) const = default;
};

/// `redo`: replay one undone move.
struct Redo {
    /// Always equal.
    bool operator==(const Redo&) const = default;
};

/// `new [w h]`: start an empty game.
struct NewGame {
    std::optional<BoardSize> size{};  ///< Empty: keep the current size.

    /// Compares the size.
    bool operator==(const NewGame&) const = default;
};

/// `go [time=ms] [depth=n] [nodes=n] [match=ms]`: search the position.
struct Go {
    /// Limits typed by the user. `time=0` and `match=0` mean no limit (empty field).
    Limits limits{};
    /// False: no `time=` was typed, so the session applies the startup `--time`. True with an
    /// empty turnTime: `time=0`, search until stopped.
    bool timeGiven{false};

    /// Compares limits and timeGiven.
    bool operator==(const Go&) const = default;
};

/// `analyze <coord> [<coord>...]`: analyse exactly these cells (owner decision 2026-11-28); a
/// bare `analyze` is a parse error.
struct Analyze {
    std::vector<CoordSpec> cells{};  ///< At least one, in typed order; resolved by the session.

    /// Compares the cells.
    bool operator==(const Analyze&) const = default;
};

/// `stop`: stop the running search or command.
struct Stop {
    /// Always equal.
    bool operator==(const Stop&) const = default;
};

/// `rule <freestyle|standard|renju> [opening free|swap1|swap2] [maxmoves N]`.
struct SetRule {
    BoardRule                  board{BoardRule::Freestyle};  ///< Win condition.
    std::optional<OpeningRule> opening{};   ///< Empty when not typed; the game decides.
    std::optional<int>         maxMoves{};  ///< Empty when not typed; positive when given.

    /// Compares every field.
    bool operator==(const SetRule&) const = default;
};

/// `layout block <coord>`: block a cell; whether a second block unblocks it is the game's call.
struct LayoutBlock {
    CoordSpec at{};  ///< The cell.

    /// Compares the cell.
    bool operator==(const LayoutBlock&) const = default;
};

/// `layout torus on|off`: wrap the board edges or not.
struct LayoutTorus {
    bool on{};  ///< True for `on`.

    /// Compares the flag.
    bool operator==(const LayoutTorus&) const = default;
};

/// `layout portal <a> <b>`: link two cells.
struct LayoutPortal {
    CoordSpec a{};  ///< First cell.
    CoordSpec b{};  ///< Second cell.

    /// Compares both cells.
    bool operator==(const LayoutPortal&) const = default;
};

/// `cmd <NAME> [args...] [--until <token>] [--force]`: send a typed engine command.
struct Cmd {
    std::string name{};  ///< Command head, as typed.
    /// Arguments as typed (quotes removed). Kept as text: a `h8` argument needs the board
    /// height, so the session turns them into Values.
    std::vector<std::string>   args{};
    std::optional<std::string> until{};  ///< `--until`: the reply token that ends the command.
    bool                       force{};  ///< `--force`: stop the running work first.

    /// Compares every field.
    bool operator==(const Cmd&) const = default;
};

/// `raw <line>`: send a line to the engine as is.
struct Raw {
    std::string line{};  ///< The rest of the input after `raw `, verbatim.

    /// Compares the line.
    bool operator==(const Raw&) const = default;
};

/// `engine restart`: start a new engine process.
struct EngineRestart {
    /// Always equal.
    bool operator==(const EngineRestart&) const = default;
};

/// `save <file>`: write the game as a command script.
struct Save {
    std::string path{};  ///< Target file; quote it when it holds spaces.

    /// Compares the path.
    bool operator==(const Save&) const = default;
};

/// `load <file>`: replay a command script.
struct Load {
    std::string path{};  ///< Source file; quote it when it holds spaces.

    /// Compares the path.
    bool operator==(const Load&) const = default;
};

/// `quit`: leave the app.
struct Quit {
    /// Always equal.
    bool operator==(const Quit&) const = default;
};

/// `help [command]`: show the in-app help overlay (optionally focused on `topic`).
struct Help {
    std::optional<std::string> topic{};  ///< Optional command name.

    /// Compares the topic.
    bool operator==(const Help&) const = default;
};

/// Which extension map an `ext` command changes.
enum class ExtTarget {
    Rule,   ///< Rules::extensions.
    Layout  ///< BoardLayout::extensions.
};

/// `ext rule <key> <value>` / `ext layout <key> <value>`: set one extension entry.
struct ExtSet {
    ExtTarget   target{ExtTarget::Rule};  ///< Map to change.
    std::string key{};                    ///< Entry name, as the engine encoder knows it.
    Value       value{};                  ///< Typed by inferValue.

    /// Compares every field.
    bool operator==(const ExtSet&) const = default;
};

/// `ext clear`: remove every rule and layout extension entry.
struct ExtClear {
    /// Always equal.
    bool operator==(const ExtClear&) const = default;
};

/// `<ext-command> [args...] [--force]`: run a command from an `--ext` file (CLI-09).
struct ExtCall {
    std::string name{};  ///< The extension command's CLI name.
    /// Arguments as typed (quotes removed); the session types them against the definition.
    std::vector<std::string> args{};
    bool                     force{};  ///< `--force`: stop the running work first.

    /// Compares every field.
    bool operator==(const ExtCall&) const = default;
};

/// One parsed command line.
using Action = std::variant<Play, PlayBest, Undo, Redo, NewGame, Go, Analyze, Stop, SetRule,
                            LayoutBlock, LayoutTorus, LayoutPortal, Cmd, Raw, EngineRestart, Save,
                            Load, Quit, Help, ExtSet, ExtClear, ExtCall>;

/// Parses one command line. Nothing is sent and no state changes; coordinates are not checked
/// against a board. A first word in `extensions` (extension-file command names, never a built-in
/// one) gives ExtCall. Errors point at the offending word (or the value after `=`), or one past
/// the end of the line when an argument is missing.
[[nodiscard]] std::expected<Action, ParseError> parseCommand(
    std::string_view line, std::span<const std::string> extensions = {});

/// Types an extension value: `true`/`false` -> bool, an integer -> int64, a decimal -> double,
/// `x,y` -> Coord, anything else (or a quoted word) -> string. A `h8` word stays a string because
/// the letter form needs the board height.
[[nodiscard]] Value inferValue(const Token& token);

/// Returns the first words of every built-in command, sorted.
[[nodiscard]] std::span<const std::string_view> commandNames() noexcept;

/// True when `name` is a built-in command name or short command alias (`p`, `n`, `q`, `a`, `u`,
/// `r`). Used by the extension loader to prevent name collisions.
[[nodiscard]] bool isReservedCommandName(std::string_view name) noexcept;

/// Returns a concise one-line usage description for built-in command (or alias) `name`, or empty
/// when `name` is not a built-in command.
[[nodiscard]] std::string_view commandHelp(std::string_view name) noexcept;

/// Returns the command names starting with `prefix`, sorted: the built-in ones plus `extra`
/// (extension-file commands). Duplicates appear once; an empty prefix matches every name.
[[nodiscard]] std::vector<std::string> completeCommandName(std::string_view             prefix,
                                                           std::span<const std::string> extra = {});

/// Returns subcommand or flag completions for `command` given `priorArgs` already typed before the
/// current word `prefix` (rule, layout, engine, ext, play, cmd, and extension commands in `extra`),
/// sorted and deduplicated.
[[nodiscard]] std::vector<std::string> completeArgument(std::string_view                  command,
                                                        std::span<const std::string_view> priorArgs,
                                                        std::string_view                  prefix,
                                                        std::span<const std::string> extra = {});

}  // namespace gomo::cli
