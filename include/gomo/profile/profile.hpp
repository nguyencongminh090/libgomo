// Engine profile model (profile layer, ADR-05, design EP-08): an engine's extra commands and output
// shapes as plain data, and the declarative mapping of a matched line to a SearchEvent.
// Protocol-neutral and I/O-free; loaders (EP-03) fill it, adapters (EP-04, EP-05) apply it.
#pragma once

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gomo/core/capabilities.hpp"
#include "gomo/core/score.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/core/value.hpp"
#include "gomo/profile/options.hpp"
#include "gomo/profile/request.hpp"

namespace gomo::profile {

/// The type of a command argument or a shape field.
enum class ArgType {
    Int,     ///< int64 (`3`, `-1`).
    Double,  ///< A decimal number.
    Bool,    ///< `true`/`false`, `1`/`0`, `yes`/`no`, `on`/`off`.
    Coord,   ///< One cell, `x,y` (0-based).
    Coords,  ///< One or more cells; for a command argument, only the last one.
    String,  ///< The word as is.
    Score    ///< A score capture (eval or mate); available only in output rules.
};

/// Where a definition came from, for `file:line` messages.
struct Source {
    std::string file{};  ///< The file name as given to the loader.
    int         line{};  ///< 1-based line number.

    /// Compares file and line.
    bool operator==(const Source&) const = default;
};

/// When a profile command is finished; a set of alternatives, any one of which ends it.
struct Until {
    /// A terminal event (isTerminal). profile::completion ends on one whether or not this is set.
    bool                     terminal{};
    bool                     error{};       ///< An engine error reply; the caller classifies it.
    std::vector<std::string> customTags{};  ///< A CustomEvent with one of these tags.
    /// A reply line starting with one of these texts, or a CustomEvent with it as its tag
    /// (matchesToken).
    std::vector<std::string> tokens{};

    /// Compares every field.
    bool operator==(const Until&) const = default;
};

/// A command the engine understands beyond its protocol, sent through CommandPort::execute.
struct CommandDef {
    /// The command's word for users (`vcn`). Whether it clashes with a product's own command
    /// words is the product's check, not the profile's.
    std::string          name{};
    std::string          head{};  ///< The engine head (`YXVCN`, `INFO VCTHREAD`); args follow it.
    std::vector<ArgType> args{};  ///< Argument types, in order; Coords only last.
    /// The protocol sets up the current position first (no search) before the command.
    bool setupPosition{false};
    /// The moves and walls of the position follow the head, one line each.
    bool                       blockPosition{false};
    std::optional<std::string> terminator{};  ///< Last line (e.g. `DONE`), when set.
    /// Empty: done once written, any output is discarded. Otherwise runs until one of these.
    std::optional<Until> until{};
    bool                 force{false};  ///< Stop the running work first, always.
    /// One line for help and introspection; may be empty; no control character.
    std::string doc{};
    Source      source{};  ///< Its file and line.

    /// Compares every field.
    bool operator==(const CommandDef&) const = default;
};

/// One typed field captured by a shape or frame rule.
struct Field {
    std::string name{};                 ///< The field key, unique in its definition.
    ArgType     type{ArgType::String};  ///< How the captured text is typed.

    /// Compares name and type.
    bool operator==(const Field&) const = default;
};

/// Which SearchEvent a shape's match becomes (ADR-05 rule 2).
enum class Target {
    Custom,  ///< CustomEvent{tag, fields}.
    Info,    ///< InfoEvent, fields named by kInfoFields.
    Message  ///< MessageEvent, one field mapped to `text`.
};

/// Renames one matched field to a target field.
struct FieldMap {
    std::string from{};  ///< The shape's field name.
    std::string to{};    ///< The target field name (an InfoEvent field, `text`, or a custom key).

    /// Compares both names.
    bool operator==(const FieldMap&) const = default;
};

/// A target and a field table: how a match becomes an event, as data.
/// Custom: an empty table keeps every field in line order under its own name; otherwise only the
/// mapped fields, renamed, in table order. Info and Message: only mapped fields are used; the
/// shape's other fields are dropped.
struct EventMap {
    Target                target{Target::Custom};  ///< The event kind.
    std::string           tag{};                   ///< The CustomEvent tag; empty otherwise.
    std::vector<FieldMap> fields{};                ///< The field table.

    /// Compares every field.
    bool operator==(const EventMap&) const = default;
};

/// An output shape: a pattern whose match becomes an event through `map`.
struct ShapeDef {
    std::string        name{};     ///< The rule name; unique in a profile.
    std::string        pattern{};  ///< An ECMAScript regex as written; compiled by EP-04.
    std::vector<Field> fields{};   ///< One per capture group, in group order.
    EventMap           map{};      ///< What a match becomes.
    Source             source{};   ///< Its file and line.

    /// Compares every field.
    bool operator==(const ShapeDef&) const = default;
};

/// A single typed capture searched for in the lines of a frame (ADR-11).
struct FrameField {
    Field       field{};    ///< Name and type of the capture.
    std::string pattern{};  ///< ECMAScript regex with one capture group.

    /// Compares the field and pattern.
    bool operator==(const FrameField&) const = default;
};

/// A block of lines the engine prints: an open line, body lines, a close line (ADR-05 rule 4).
/// Each structural pattern is an ECMAScript regex found in the line (std::regex_search). A
/// complete frame becomes one event through `map`, using frameFields() and any typed captures.
struct FrameDef {
    std::string name{};   ///< The frame name; unique among the frames and shapes of a profile.
    std::string open{};   ///< A line it is found in starts the frame.
    std::string close{};  ///< A line it is found in ends the frame; tried before `body`.
    /// A line it is found in is a body line; any other line is parsed on its own while the frame
    /// stays open. Empty: every line is a body line.
    std::optional<std::string> body{};
    EventMap                   map{};     ///< What a complete frame becomes.
    Source                     source{};  ///< Its file and line.
    std::vector<FrameField>    fields{};  ///< Typed captures in declaration order.

    /// Compares every field.
    bool operator==(const FrameDef&) const = default;
};

/// The built-in String field names a frame's map reads: `open`, `lines` (body joined by newlines),
/// and `close`. Typed captures follow these fields.
[[nodiscard]] std::span<const std::string_view> frameFields();

/// Capability declarations from a profile; omitted fields keep the adapter's default (ADR-08).
struct CapabilitiesPatch {
    std::optional<bool> canStop{};              ///< Overrides Capabilities::canStop.
    std::optional<bool> blocksHost{};           ///< Overrides Capabilities::blocksHost.
    std::optional<bool> enforceableDeadline{};  ///< Overrides Capabilities::enforceableDeadline.
    std::optional<bool> rectangularBoards{};    ///< Overrides Capabilities::rectangularBoards.
    std::optional<int>  maxMultiPv{};           ///< Overrides Capabilities::maxMultiPv.
    std::optional<bool> analysisCommand{};      ///< Overrides Capabilities::analysisCommand.

    /// Returns true if no capability field has been declared.
    [[nodiscard]] bool empty() const noexcept;

    /// Applies declared fields on top of `defaults` and returns the resolved Capabilities.
    /// If enforceableDeadline is not explicitly set and the resolved engine cannot stop and
    /// blocks the host, enforceableDeadline becomes false (ADR-06, ADR-08).
    [[nodiscard]] Capabilities resolve(Capabilities defaults = {}) const noexcept;

    /// Compares every optional field.
    bool operator==(const CapabilitiesPatch&) const = default;
};

/// A pattern matching an explicit engine ERROR line that breaks protocol synchronization (ADR-08).
struct FatalErrorDef {
    std::string pattern{};  ///< An ECMAScript regex found in the engine line.
    Source      source{};   ///< Its file and line.

    /// Compares pattern and source.
    bool operator==(const FatalErrorDef&) const = default;
};

/// Everything known about one engine: its protocol plus the definitions loaded on top of it.
/// Plain data and copyable; introspection is reading it.
struct Profile {
    std::string             protocol{};      ///< The protocol it extends (`gomocup`); may be empty.
    CapabilitiesPatch       capabilities{};  ///< Capability overrides declared by the profile.
    std::vector<CommandDef> commands{};      ///< In load order.
    std::vector<ShapeDef>   shapes{};        ///< In load order; tried in this order.
    std::vector<FrameDef>   frames{};  ///< In load order; the first whose open test fits wins.
    /// Whose point of view the engine's reported win rate uses (ADR-10).
    WinratePerspective    winratePerspective{WinratePerspective::Unknown};
    std::optional<double> winrateScale{};  ///< Raw value that represents a win probability of 1.0.
    OptionTable           options{};       ///< Typed settings declared by the profile.
    std::vector<FatalErrorDef> fatalErrors{};  ///< Fatal ERROR line patterns, in load order.
    RequestTemplate            request{};      ///< Declarative search request script (ADR-09).

    /// The command called `name`, or nullptr.
    [[nodiscard]] const CommandDef* find(std::string_view name) const;
    /// The command names, in load order.
    [[nodiscard]] std::vector<std::string> commandNames() const;
    /// The shape called `name`, or nullptr.
    [[nodiscard]] const ShapeDef* findShape(std::string_view name) const;
    /// The frame called `name`, or nullptr.
    [[nodiscard]] const FrameDef* findFrame(std::string_view name) const;
};

/// An InfoEvent field a shape may fill, and the field types that can fill it.
struct InfoField {
    std::string_view         name{};   ///< The target name in a FieldMap.
    std::span<const ArgType> types{};  ///< Accepted field types.
};

/// The InfoEvent targets: `depth`, `nodes`, `pvCount`, `elapsed` (Int ms), `score` (Int or Score),
/// `mate` (Int: n >= 0 is MateIn n, n < 0 is MatedIn -n), `pv` (Coord or Coords), and one
/// Candidate from `candidate.rank` or zero-based `candidate.index`, `.move`, `.score`,
/// `.mate`, `.visits`, `.winrate`,
/// `.drawrate` (Double) and `.pv`.
[[nodiscard]] std::span<const InfoField> infoFields();

/// The standard CustomEvent tags a product renders without knowing the engine (ADR-05 rule 2).
/// Any other tag starting with `gomo.` is reserved and rejected by checkShapeDef.
namespace tags {
inline constexpr std::string_view cell     = "gomo.cell";      ///< Annotates one board cell.
inline constexpr std::string_view status   = "gomo.status";    ///< One key/value status field.
inline constexpr std::string_view progress = "gomo.progress";  ///< Progress of a long task.
inline constexpr std::string_view reserved = "gomo.";          ///< Prefix of the standard tags.
}  // namespace tags

/// A documented field of a standard tag.
struct StandardField {
    std::string_view       name{};      ///< The CustomEvent key.
    std::optional<ArgType> type{};      ///< Its type; empty: any type.
    bool                   required{};  ///< A shape with this tag must fill it.
};

/// The fields of standard tag `tag`: `gomo.cell` coord (Coord, required), label (String), value
/// (any); `gomo.status` key (String, required), value (any, required); `gomo.progress` done (Int,
/// required), total (Int), text (String). Empty for any other tag.
[[nodiscard]] std::span<const StandardField> standardFields(std::string_view tag);

/// Checks `def` on its own: a name and head, no control character in head, terminator or doc,
/// Coords only as the last argument, and a set Until with at least one alternative. Product rules
/// (a clash with built-in words, a duplicate name) are the caller's. The error is one line.
[[nodiscard]] std::expected<void, std::string> checkCommandDef(const CommandDef& def);

/// Checks `shape` on its own: a name and pattern, unique field names, and a map that can always
/// be applied: every `from` names a field, every `to` is a target field of a type that fits,
/// no target filled twice, a Custom tag (standard tags with their documented fields, no other
/// `gomo.` tag), no tag for Info and Message, exactly one `text` for Message. The error is one
/// line.
[[nodiscard]] std::expected<void, std::string> checkShapeDef(const ShapeDef& shape);

/// Checks `frame` on its own: a name, open and close patterns, a body pattern that is not empty
/// when set, nonempty capture patterns, and a map checkShapeDef accepts for its fields.
/// Patterns are not compiled here. The error is one line.
[[nodiscard]] std::expected<void, std::string> checkFrameDef(const FrameDef& frame);

/// Checks `def` on its own: a non-empty pattern. Patterns are not compiled here. The error is one
/// line.
[[nodiscard]] std::expected<void, std::string> checkFatalErrorDef(const FatalErrorDef& def);

/// Applies `map` to the typed fields of one match (name, value), in line order. A field the
/// match lacks or whose value does not fit its target is skipped. When `winrateScale` is set,
/// candidate win rates are divided by it and kept when they fall in [0, 1]. Pure; safe on any
/// thread.
[[nodiscard]] SearchEvent toEvent(const EventMap&                                map,
                                  std::span<const std::pair<std::string, Value>> fields,
                                  std::optional<double> winrateScale = std::nullopt);

}  // namespace gomo::profile
