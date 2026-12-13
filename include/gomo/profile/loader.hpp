// Text loader for engine profiles (profile layer, ADR-05 rule 1, design EP-08): the extension
// file syntax read from a string into a Profile. No file I/O: the application reads files.
//
// One definition per line, words split by tokenize(); `#` starting a word outside quotes starts a
// comment:
//   command <name> name=<head> [args=<type>,...] [setup=position] [block=position]
//           [terminator=<line>] [until=none|<end>|<end>...] [force=yes|no]
//       <end>: terminal, error, custom:<tag>, token:<text>; <type>: int, double, bool, coord,
//       coords (last only), string.
//   parse <name> regex=<ECMAScript> [fields=<name>:<type>,...]   (one field per capture group;
//       types int, double, bool, coord, string, score). The match becomes CustomEvent{name,
//       fields}.
//   frame <name> open=<ECMAScript> close=<ECMAScript> [body=<ECMAScript>]   (EP-07) A block of
//       lines; a complete one becomes CustomEvent{name, open, lines, close} (String fields; the
//       body lines joined by `\n`). Without body= every line inside is a body line. Frame and
//       parse rule names share one namespace (both are tags).
//   field <name> regex=<ECMAScript> type=<type>   (WKR-07, ADR-11) Adds a typed field to the
//       preceding frame. Put the field lines directly after their frame and before its map.
//       The pattern has one capture group. Types are the parse types plus coords (a list of x,y
//       cells separated by whitespace). The first valid capture in the frame supplies the field.
//   map <rule-or-frame> info|message|custom:<tag> [<to>=<from>...]   (EP-07) Re-targets an
//       earlier parse rule or frame, once: its event becomes an InfoEvent (`to` an infoFields()
//       name), a MessageEvent (exactly `text=<from>`) or CustomEvent{tag} (a standard tag such as
//       gomo.cell with its standardFields(), or a name). With no pairs a custom map keeps every
//       field. A command waiting for `custom:<rule>` then needs the new tag.
//   doc <command> <text>...   (EP-07) One help line for an earlier command (words joined by one
//       space).
//   capabilities [can_stop=<bool>] [blocks_host=<bool>] [enforceable_deadline=<bool>]
//                [rectangular=<bool>] [max_multi_pv=<int>] [analysis=<bool>]   (WKR-08, ADR-08)
//       Declares engine capabilities; omitted keys keep adapter defaults or earlier declarations.
//   option <name> type=<int|double|bool|string> [min=<value>] [max=<value>] [default=<value>]
//          setter="command {value}"   (WKR-09, ADR-08)
//       Bounds are inclusive and numeric. Defaults describe engine settings for introspection.
//       The setter is a single line with one {value}, replaced using gomo::format(Value).
//       The standard name pvCount accepts positive integers.
//   limit <turnTime|matchTime|maxDepth|maxNodes> option=<name>   (WKR-09, ADR-08)
//       Maps one search limit to a previously defined int option. Times are in milliseconds.
//   fatal regex=<ECMAScript>   (WKR-10, ADR-08)
//       Declares a fatal engine ERROR pattern. An explicit ERROR line matching any fatal pattern
//       ends the running search with an ErrorEvent and moves the adapter to EngineState::Desynced.
//   winrate [perspective=side-to-move|black|white|unknown] [scale=<positive number>]
//       Declares the engine's viewpoint (ADR-10) and raw value for a probability of 1 (ADR-11).
//       At least one key is required. Mapped win rates are left as reported if scale is omitted.
//   rule-map board=<freestyle|standard|renju> [opening=<free|swap1|swap2>]
//            [ext=<key>=<val>,...] value=<text>   (WKR-11, ADR-09)
//       Maps one exact (board, opening, extensions) rule combination to the text substituted for
//       `{rule}` in a search request template. Duplicate rule keys are rejected.
//   request [when=<cond>] limits=options
//   request [when=<cond>] [unless=<cond>]
//             line="<template>" | each=<wall|portal|root_exclusion> line="<template>"
//           | block="<head>" (move="<tmpl>" [wall="<tmpl>"] | each=<loop> entry="<tmpl>")
//             terminator="<end>"   (WKR-11, ADR-09)
//       Appends one ordered step to Profile::request. A step runs if when holds (default always)
//       and unless does not (default no exclusion). Both use the same conditions (ADR-13).
//       Conditions: always, square, rect, max_moves,
//       torus, empty_board, has_board_entries, no_moves, has_moves, has_walls, has_portals,
//       has_root_exclusions, no_root_exclusions, multi_pv.
// Any other head (`rule`, `layout`, ...) is returned to the caller as an UnknownLine.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/core/value.hpp"
#include "gomo/profile/profile.hpp"
#include "gomo/profile/tokenizer.hpp"

namespace gomo::profile {

/// A rejected line; the rest of the text still loads.
struct LoadError {
    Source      source{};  ///< Its file and line.
    std::string text{};    ///< What is wrong, one line.

    /// Returns `file:line: text`.
    [[nodiscard]] std::string message() const;
    /// Compares source and text.
    bool operator==(const LoadError&) const = default;
};

/// A line whose head the loader does not know (`rule`, `layout`, or anything else), left to the
/// caller. `words[0]` is the head; a quoted head is never a known one.
struct UnknownLine {
    Source             source{};  ///< Its file and line.
    std::vector<Token> words{};   ///< The line's words after comment removal; never empty.

    /// Compares source and words.
    bool operator==(const UnknownLine&) const = default;
};

/// What one load() call found besides the definitions it added.
struct LoadResult {
    std::vector<LoadError>   errors{};   ///< In line order.
    std::vector<UnknownLine> unknown{};  ///< In line order.
};

/// Product rules the loader cannot know, such as a product's own command words. Each hook gets a
/// name that passed the name syntax, before the duplicate check, and returns the error text to
/// reject the line, or nothing to accept it. An empty hook accepts every name.
struct LoadChecks {
    /// Checks a `command` name.
    std::function<std::optional<std::string>(std::string_view name)> commandName{};
    /// Checks a tag: a `parse` rule or `frame` name, or a `map` custom tag outside `gomo.`.
    std::function<std::optional<std::string>(std::string_view name)> shapeName{};
};

/// Parses `text`, named `file` in messages, appends its valid `command`, `parse`, `frame`,
/// `option`, `fatal`, `rule-map` and `request` definitions to `into`, adds `limit` bindings and
/// `field` captures, and applies its `map` and `doc` lines to definitions `into` already holds
/// (also from an earlier call). A bad line is skipped and reported, leaving `into` as it was; so
/// is a name `into` already holds or that `checks` rejects. Lines with any other head are returned
/// unread, except one that does not tokenize (an unterminated quote), which is an error whatever
/// its head. Never throws except std::bad_alloc.
[[nodiscard]] LoadResult load(std::string_view file, std::string_view text, Profile& into,
                              const LoadChecks& checks = {});

/// Types one captured field text: Int, Double, Bool (`true`/`1`/`yes`/`on` and their opposites),
/// String, Score, and Coord as `x,y` within the largest board. Empty when the text does not fit the
/// type, and always for Coords. Pure; safe on any thread.
[[nodiscard]] std::optional<Value> fieldValue(ArgType type, std::string_view text);

}  // namespace gomo::profile
