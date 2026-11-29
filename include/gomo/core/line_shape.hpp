// Line shapes (core): a keyword or prefix plus typed slots, the event a match maps to, and a set
// that matches a line by fixed precedence tiers (ADR-04 rules 1, 3 and 6). Pure; no I/O.
#pragma once

#include <array>
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gomo/core/record.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/core/token.hpp"

namespace gomo::grammar {

/// How a shape recognises the start of a line.
enum class HeadKind {
    None,     ///< No head: the slots start at the first lexeme.
    Keyword,  ///< The first word must equal `headText` exactly (case-sensitive).
    Prefix    ///< The line must start with `headText`; the slots read the text after it.
};

/// One typed position of a shape: a lexeme read as `kind`, or, with `record` set, the rest of
/// the line read as key-value fields.
struct Slot {
    std::string    name{};                      ///< Key for ShapeMatch::find; unique in a shape.
    lex::TokenKind kind{lex::TokenKind::Text};  ///< How the lexeme is read; Text takes the rest.
    /// Set for a Record slot (kind Text, last slot): the rest of the line read with this spec.
    std::optional<RecordSpec> record{};
};

/// A slot's name and the token its lexeme was read as.
struct SlotValue {
    /// A copy of the shape's Slot::name, so a match may outlive its shape (matchShape on a
    /// temporary shape); a short name stays in the string's inline buffer, with no allocation.
    std::string name{};
    lex::Token  token{};  ///< Owned typed value.

    std::optional<Record> record{};  ///< The fields of a Record slot; empty for other slots.
};

/// What a shape matched in one line. Slot names and tokens are owned; `line` and the views of a
/// Record point into the line given to the matcher and are valid only while that line is.
struct ShapeMatch {
    std::string_view       line{};   ///< The line as given to the matcher, untrimmed.
    std::vector<SlotValue> slots{};  ///< One per slot, in declaration order.

    /// The token of the slot called `name`; nullptr when the shape has no such slot.
    [[nodiscard]] const lex::Token* find(std::string_view name) const;

    /// The fields of the Record slot called `name`; nullptr when there is no such slot or it is
    /// not a Record slot.
    [[nodiscard]] const Record* record(std::string_view name) const;

    /// The value of slot `name` when its alternative is `T`; nullptr otherwise.
    template <class T> [[nodiscard]] const T* get(std::string_view name) const {
        const lex::Token* token = find(name);
        return token ? std::get_if<T>(&token->value) : nullptr;
    }
};

/// Turns a match into an event. Total: once the head and every slot fit, the shape owns the
/// line, so a tier-1 line can never fall through to a lower tier.
using ShapeMapper = std::function<SearchEvent(const ShapeMatch&)>;

/// A matcher written as code (for example an application's regex rule, GRAM-08). It receives
/// the raw line; empty means no match, so the next shape is tried.
using LineMatcher = std::function<std::optional<SearchEvent>(std::string_view)>;

/// A line shape as plain data. A pattern shape (head and/or slots, with `toEvent`) or a custom
/// shape (`custom` only), never both; checkShape says which combinations are valid.
struct LineShape {
    std::string       name{};                ///< Names the shape in errors and diagnostics.
    HeadKind          head{HeadKind::None};  ///< How `headText` is matched.
    std::string       headText{};            ///< The keyword or prefix; unused for None.
    std::vector<Slot> slots{};               ///< Typed slots after the head, in line order.
    std::string       separators{};          ///< Extra split characters besides blanks.
    ShapeMapper       toEvent{};             ///< Event of a pattern match; empty for custom.
    LineMatcher       custom{};              ///< Code matcher; when set, the pattern is unused.
};

/// Builds a LineShape step by step; checks nothing (ShapeSet::add and checkShape do).
class ShapeBuilder {
  public:
    /// Starts a shape called `name` with no head, no slots and no separators.
    explicit ShapeBuilder(std::string name);

    /// Sets the head to Keyword `word`; replaces any earlier keyword or prefix.
    ShapeBuilder& keyword(std::string word);
    /// Sets the head to Prefix `text`; replaces any earlier keyword or prefix.
    ShapeBuilder& prefix(std::string text);
    /// Appends a slot called `name` read as `kind`.
    ShapeBuilder& slot(std::string name, lex::TokenKind kind);
    /// Appends a Record slot called `name`: the rest of the line read with `spec`. It takes the
    /// rest, so it must be the last slot.
    ShapeBuilder& record(std::string name, RecordSpec spec);
    /// Sets the extra split characters (each character of `chars` is one separator).
    ShapeBuilder& separators(std::string chars);

    /// The shape with `mapper` as its event mapping.
    [[nodiscard]] LineShape map(ShapeMapper mapper) const;
    /// The shape mapping every match to a copy of `event`.
    [[nodiscard]] LineShape emit(SearchEvent event) const;

  private:
    LineShape shape_;
};

/// A custom shape called `name` that matches with `matcher` instead of a pattern.
[[nodiscard]] LineShape customShape(std::string name, LineMatcher matcher);

/// Checks that `shape` is well formed; the error is a one-line reason naming the shape.
[[nodiscard]] std::expected<void, std::string> checkShape(const LineShape& shape);

/// Matches `line` against the pattern of `shape` alone, without running its mapper; empty when
/// it does not match or `shape` is a custom shape. Used by framing (GRAM-05) and diagnostics.
[[nodiscard]] std::optional<ShapeMatch> matchShape(const LineShape& shape, std::string_view line);

/// Precedence tier of a shape (ADR-04 rule 3); a lower number is tried first.
enum class Tier {
    Terminal = 1,  ///< Lines that end a search (move, SWAP, fatal ERROR); nothing overrides them.
    User     = 2,  ///< User and profile shapes.
    Builtin  = 3,  ///< Built-in non-terminal shapes (MESSAGE info, ABOUT).
    Fallback = 4   ///< No shape matched; takes no shapes.
};

/// Which shape produced an event.
struct ShapeResult {
    SearchEvent event{};               ///< The mapped event, or UnparsedEvent for Fallback.
    Tier        tier{Tier::Fallback};  ///< Tier of the winning shape.
    std::size_t index{};               ///< 0-based position in its tier; 0 for Fallback.
};

/// Shapes in precedence tiers. Matching is const and keeps no state, so one set may be shared by
/// several threads once no more shapes are added.
class ShapeSet {
  public:
    /// Appends `shape` to `tier`, after the shapes already there. Fails with checkShape's
    /// reason, or when `tier` is Fallback; the set is unchanged on failure.
    [[nodiscard]] std::expected<void, std::string> add(Tier tier, LineShape shape);

    /// Tries Terminal, then User, then Builtin, each in declaration order; the first shape that
    /// matches wins. Without a match: UnparsedEvent holding `line` unchanged and its guessed
    /// tokens (lex::guessTokens), tier Fallback.
    [[nodiscard]] ShapeResult match(std::string_view line) const;
    /// match(line).event.
    [[nodiscard]] SearchEvent parse(std::string_view line) const;

    /// Number of shapes in `tier`; 0 for Fallback.
    [[nodiscard]] std::size_t size(Tier tier) const;

  private:
    std::array<std::vector<LineShape>, 3> tiers_{};  // Terminal, User, Builtin
};

}  // namespace gomo::grammar
