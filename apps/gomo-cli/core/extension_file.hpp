// The `--ext` extension file (app core layer, planning gomo-cli "Extension file (F8)", EP-06): the
// library loader (profile::load, gomo/profile/loader.hpp) reads the `command` and `parse` lines
// into a profile::Profile; this file adds gomo-cli's own parts. Pure: the TUI reads the file, the
// wiring compiles the profile's shapes into a LineParser. No protocol here.
//
// gomo-cli's parts:
//   rule <key>=<value> ... / layout <key>=<value> ...   (value typed by inferValue)
//   the product checks given to profile::load: no command named like a built-in command, no
//   parse rule named `about` (the ABOUT reply's tag);
//   command arguments typed from command-line words, where a cell may be `h8` (commandArgs).
#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "gomo/core/value.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::cli {

/// A `rule` or `layout` entry: stored in Rules::extensions or BoardLayout::extensions.
struct ExtEntry {
    ExtTarget       target{ExtTarget::Rule};  ///< Which map.
    std::string     key{};                    ///< Entry name.
    Value           value{};                  ///< Typed by inferValue.
    profile::Source source{};                 ///< Its file and line.

    /// Compares every field.
    bool operator==(const ExtEntry&) const = default;
};

/// Every definition loaded so far, from all `--ext` files in order.
struct Extensions {
    profile::Profile      profile{};  ///< The commands and parse rules (shapes), in file order.
    std::vector<ExtEntry> entries{};  ///< In file order; a later key overrides.
};

/// Returns gomo-cli's checks for profile::load: a command name that is a built-in command word
/// (commandNames) and the parse rule name `about` are rejected.
[[nodiscard]] profile::LoadChecks cliLoadChecks();

/// Parses one extension file `text` named `file` and appends its valid definitions to `into`:
/// `command`, `parse`, `frame`, `map` and `doc` lines through profile::load with cliLoadChecks,
/// `rule` and `layout` lines as entries. A name already defined (also by an earlier file) is an
/// error; any other head is `unknown definition`. Returns the errors in line order; never throws
/// except std::bad_alloc.
std::vector<profile::LoadError> loadExtensionFile(std::string_view file, std::string_view text,
                                                  Extensions& into);

/// Types the arguments of extension command `def` against `def.args`; a letter cell needs
/// `boardHeight`. Each Coord must lie on a `boardWidth` x `boardHeight` board. Error: one line
/// for the user (wrong count, a word that does not fit its type, a cell off the board).
[[nodiscard]] std::expected<std::vector<Value>, std::string> commandArgs(
    const profile::CommandDef& def, std::span<const std::string> args, int boardWidth,
    int boardHeight);

/// Returns the `help <name>` line of extension command `def`: its name, one `<type>` per
/// argument (`<coords>...` for a last Coords) and, when it has a doc, ` -- ` and the doc.
[[nodiscard]] std::string extensionHelp(const profile::CommandDef& def);

}  // namespace gomo::cli
