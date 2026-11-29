// Frozen copy of gomo-cli's extension file module before EP-06 (test oracle, never edited): the
// old tests of the `--ext` syntax run against it, and the EP-06 tests compare gomo-cli's loader on
// profile::load with it. Only the namespace and this comment differ from the app's last version.
//
// The `--ext` extension file (app core layer, planning gomo-cli "Extension file (F8)"): text ->
// validated command, parse-rule and rule/layout definitions. Pure: the TUI reads the file, the
// wiring turns the definitions into Commands, a LineParser and encoder lines. No protocol here.
//
// Format, one definition per line, words split by tokenize(); `#` outside quotes starts a comment:
//   command <cli-name> name=<head> [args=<type>,...] [setup=position] [block=position]
//           [terminator=<line>] [until=none|terminal|<end>|<end>...] [force=yes|no]
//       <end>: terminal, error, custom:<tag>, token:<text>; <type>: int, double, bool, coord,
//       coords (last only, one or more cells), string.
//   parse <tag> regex=<ECMAScript> [fields=<name>:<type>,...]   (one field per capture group;
//       types int, double, bool, coord, string)
//   rule <key>=<value> ... / layout <key>=<value> ...            (value typed by inferValue)
#pragma once

#include <expected>
#include <memory>
#include <optional>
#include <regex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "gomo/core/value.hpp"

namespace gomo::cli::legacy_ext {

/// The type of a command argument or a parse-rule field.
enum class ExtType {
    Int,     ///< int64 (`3`, `-1`).
    Double,  ///< A decimal number.
    Bool,    ///< `true`/`false`, `1`/`0`, `yes`/`no`, `on`/`off`.
    Coord,   ///< A cell: `h8` or `x,y` for an argument, `x,y` (0-based) for a field.
    Coords,  ///< One or more cells: the remaining arguments (arguments only, last).
    String   ///< The word as is.
};

/// Where a definition came from, for `file:line` messages.
struct ExtSource {
    std::string file{};  ///< The file name as given to the loader.
    int         line{};  ///< 1-based line number.

    /// Compares file and line.
    bool operator==(const ExtSource&) const = default;
};

/// When an extension command is finished (`until=`); a set of alternatives.
struct ExtUntil {
    bool                     terminal{};    ///< A terminal event (a move, swap, a fatal error).
    bool                     error{};       ///< An engine error reply (Gomocup `ERROR ...`).
    std::vector<std::string> customTags{};  ///< `custom:<tag>`: a CustomEvent with this tag.
    std::vector<std::string> tokens{};      ///< `token:<text>`: a reply line starting with it.

    /// Compares every field.
    bool operator==(const ExtUntil&) const = default;
};

/// A `command` line: a new CLI command sent through CommandPort::execute.
struct ExtCommandDef {
    std::string          name{};  ///< The CLI word (`vcn`); never a built-in command name.
    std::string          head{};  ///< The engine head (`YXVCN`, `INFO VCTHREAD`); args follow it.
    std::vector<ExtType> args{};  ///< Argument types, in order; Coords only last.
    /// `setup=position`: the protocol sets up the current position first (no search).
    bool setupPosition{false};
    /// `block=position`: the moves and walls follow the head, one line each.
    bool                       blockPosition{false};
    std::optional<std::string> terminator{};  ///< Last line (e.g. `DONE`), when set.
    /// Empty: `until=none` (done once written). Otherwise the command runs until one of these.
    std::optional<ExtUntil> until{};
    bool                    force{false};  ///< `force=yes`: stop the running work first, always.
    ExtSource               source{};      ///< Its file and line.

    /// Compares every field.
    bool operator==(const ExtCommandDef&) const = default;
};

/// One typed capture group of a parse rule.
struct ExtField {
    std::string name{};                 ///< The CustomEvent field key.
    ExtType     type{ExtType::String};  ///< Never Coords.

    /// Compares name and type.
    bool operator==(const ExtField&) const = default;
};

/// A `parse` line: a regex whose match becomes CustomEvent{tag, fields}.
struct ExtParseRule {
    std::string           tag{};      ///< The rule name and the CustomEvent tag.
    std::string           pattern{};  ///< The regex as written.
    std::vector<ExtField> fields{};   ///< One per capture group, in group order.
    /// Compiled once at load (ECMAScript). Shared and never changed afterwards, so copies of a
    /// LineParser holding it may run on any thread (std::regex matching is const).
    std::shared_ptr<const std::regex> regex{};
    ExtSource                         source{};  ///< Its file and line.
};

/// A `rule` or `layout` entry: stored in Rules::extensions or BoardLayout::extensions.
struct ExtEntry {
    ExtTarget   target{ExtTarget::Rule};  ///< Which map.
    std::string key{};                    ///< Entry name.
    Value       value{};                  ///< Typed by inferValue.
    ExtSource   source{};                 ///< Its file and line.

    /// Compares every field.
    bool operator==(const ExtEntry&) const = default;
};

/// A rejected line: the rest of the file still loads (planning: the CLI starts without it).
struct ExtError {
    ExtSource   source{};  ///< Its file and line.
    std::string text{};    ///< What is wrong.

    /// Returns `file:line: text`.
    [[nodiscard]] std::string message() const;
    /// Compares source and text.
    bool operator==(const ExtError&) const = default;
};

/// Every definition loaded so far, from all `--ext` files in order.
struct Extensions {
    std::vector<ExtCommandDef> commands{};    ///< In file order.
    std::vector<ExtParseRule>  parseRules{};  ///< In file order; tried in this order.
    std::vector<ExtEntry>      entries{};     ///< In file order; a later key overrides.

    /// The CLI names of the commands, for completion and parsing.
    [[nodiscard]] std::vector<std::string> commandNames() const;
    /// The command named `name`, or nullptr.
    [[nodiscard]] const ExtCommandDef* find(std::string_view name) const;
};

/// Parses one extension file `text` named `file` and appends its valid definitions to `into`.
/// A command name that is built in or already defined (also by an earlier file), a parse tag
/// already used, `about` as a tag, a bad regex or a field count that differs from the capture
/// groups are errors. Returns the errors in line order; never throws.
std::vector<ExtError> parseExtensionFile(std::string_view file, std::string_view text,
                                         Extensions& into);

/// Types one parse-rule field from captured text: Int, Double, Bool, String, and Coord as `x,y`.
/// Empty when the text does not fit the type. Pure; safe on any thread.
[[nodiscard]] std::optional<Value> fieldValue(ExtType type, std::string_view text);

/// Types the typed arguments of an extension command against `def.args`; a letter cell needs
/// `boardHeight`. Each Coord must lie on a `boardWidth` x `boardHeight` board. Error: one line
/// for the user (wrong count, a word that does not fit its type, a cell off the board).
[[nodiscard]] std::expected<std::vector<Value>, std::string> commandArgs(
    const ExtCommandDef& def, std::span<const std::string> args, int boardWidth, int boardHeight);

}  // namespace gomo::cli::legacy_ext
