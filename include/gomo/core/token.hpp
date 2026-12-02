// Typed lexical units of engine text (core): a lexeme splitter, one parser and one formatter
// per unit, and an owning Token. Pure, total, never throws; no I/O (ADR-04 rules 4 and 6).
//
// Relation to gomo::Value: Value is the type of extension arguments and CustomEvent fields;
// Token is what a line's text means. Int, Natural and Count map to Value's std::int64_t; Double
// and both Rates to double; Coord and Label to Coord; Text to std::string. formatInt,
// formatDouble and formatCoord print exactly what gomo::format(Value) prints for those values.
// RelativeMove has no Value alternative: its colour is relative to the side to move, while
// Value's Move carries an absolute Side. Range, Score and Duration have none either.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gomo/core/coord.hpp"
#include "gomo/core/score.hpp"

namespace gomo::lex {

/// A span of a line produced by the splitters. A view: valid only while the line is.
struct Lexeme {
    std::string_view text{};    ///< The characters, never empty for splitLexemes.
    std::size_t      column{};  ///< 0-based byte offset of `text` in the line given to the split.

    /// Compares text content and column.
    bool operator==(const Lexeme&) const = default;
};

/// Splits `line` into words at blanks (space, tab, CR, LF) and at any character of `separators`.
/// Blanks and separators are dropped, and so are empty words.
[[nodiscard]] std::vector<Lexeme> splitLexemes(std::string_view line,
                                               std::string_view separators = {});

/// Splits `line` at every occurrence of `delimiter` (for example "|") into fields, trimmed of
/// blanks on both sides; empty fields are kept, so the result is never empty. An empty
/// `delimiter` gives one field.
[[nodiscard]] std::vector<Lexeme> splitFields(std::string_view line, std::string_view delimiter);

/// The text of `line` from `column` to the end, trailing blanks removed; empty when `column` is
/// past the end. Inner spacing is kept, so it is the Text unit ("rest of the line").
[[nodiscard]] std::string_view restOfLine(std::string_view line, std::size_t column);

/// A depth range such as `10-14` (depth and selective depth), or a single number.
struct Range {
    int                low{};   ///< First number, >= 0.
    std::optional<int> high{};  ///< Second number, >= 0; empty when the text had no `-`.

    /// Compares both ends.
    bool operator==(const Range&) const = default;
};

/// Colour of a stone in a board record, relative to the side to move (Gomocup `x,y,c`).
enum class Stone {
    Own      = 1,  ///< A stone of the side to move.
    Opponent = 2,  ///< A stone of the other side.
    Wall     = 3   ///< A blocked point.
};

/// A board record `x,y,c`: a point and its relative colour.
struct RelativeMove {
    Coord coord{};            ///< 0-based point, origin top-left.
    Stone stone{Stone::Own};  ///< Relative colour.

    /// Compares point and colour.
    constexpr bool operator==(const RelativeMove&) const = default;
};

/// Signed decimal integer: optional `-`, digits; no `+`, no blanks, fits std::int64_t.
[[nodiscard]] std::optional<std::int64_t> parseInt(std::string_view text);
/// Non-negative decimal integer: digits only (no sign at all), fits int.
[[nodiscard]] std::optional<int> parseNatural(std::string_view text);
/// Node or visit count: a plain integer, or a decimal with a K, M, G or T suffix (`1.25M`),
/// rounded to the nearest integer; empty when negative or above 9e18.
[[nodiscard]] std::optional<std::int64_t> parseCount(std::string_view text);
/// Range `low-high` or `low`, both Natural.
[[nodiscard]] std::optional<Range> parseRange(std::string_view text);
/// Score: an int (Eval), `+M<n>` (MateIn n), `-M<n>` (MatedIn n), `+M*` (MateUnknown) or `-M*`
/// (MatedUnknown), n Natural.
[[nodiscard]] std::optional<Score> parseScore(std::string_view text);
/// Point `x,y`, both Natural (0-based). No label form, no blanks.
[[nodiscard]] std::optional<Coord> parseCoord(std::string_view text);
/// Point label: one column letter A..Z (no I skipped) then a 1-based row; `A1` is 0,0.
[[nodiscard]] std::optional<Coord> parseLabel(std::string_view text);
/// Board record `x,y,c` with x and y Natural and c exactly `1`, `2` or `3`.
[[nodiscard]] std::optional<RelativeMove> parseMove(std::string_view text);
/// Percentage 0..100 (`50.00`) returned as a rate 0..1; no sign, finite.
[[nodiscard]] std::optional<double> parsePercentRate(std::string_view text);
/// Rate written as 0..1 (`0.56`); no sign, finite.
[[nodiscard]] std::optional<double> parseUnitRate(std::string_view text);
/// Decimal floating-point number as std::from_chars reads it; needs a digit, so `inf` and `nan`
/// are rejected.
[[nodiscard]] std::optional<double> parseDouble(std::string_view text);
/// Duration `<n>ms`, `<n>s`, `<n>min` or `<n>h`, n Natural.
[[nodiscard]] std::optional<std::chrono::milliseconds> parseDuration(std::string_view text);

/// Decimal text of `value`, as gomo::format(Value) prints an integer.
[[nodiscard]] std::string formatInt(std::int64_t value);
/// Exact decimal text of `count`, no suffix, so it parses back unchanged.
[[nodiscard]] std::string formatCount(std::int64_t count);
/// `low-high`, or `low` when there is no high end.
[[nodiscard]] std::string formatRange(const Range& range);
/// Eval as its integer, MateIn as `+M<n>`, MatedIn as `-M<n>`, MateUnknown as `+M*`, MatedUnknown
/// as `-M*`.
[[nodiscard]] std::string formatScore(const Score& score);
/// `x,y`, as gomo::format(Value) prints a Coord.
[[nodiscard]] std::string formatCoord(Coord coord);
/// Label of `coord`; empty when x is outside 0..25 or y is negative.
[[nodiscard]] std::optional<std::string> formatLabel(Coord coord);
/// `x,y,c` with c 1, 2 or 3.
[[nodiscard]] std::string formatMove(const RelativeMove& move);
/// `rate` times 100 in formatDouble's shortest form (0.5 gives `50`).
[[nodiscard]] std::string formatPercentRate(double rate);
/// `rate` in formatDouble's shortest form.
[[nodiscard]] std::string formatUnitRate(double rate);
/// Shortest text that reads back as the same double, as gomo::format(Value) prints a double.
[[nodiscard]] std::string formatDouble(double value);
/// `<n>ms`, always in milliseconds so it parses back unchanged.
[[nodiscard]] std::string formatDuration(std::chrono::milliseconds duration);

/// Which lexical unit a text is read as; a shape's slot type names one (ADR-04 rule 6).
enum class TokenKind {
    Int,          ///< parseInt; value std::int64_t.
    Natural,      ///< parseNatural; value std::int64_t.
    Count,        ///< parseCount; value std::int64_t.
    Range,        ///< parseRange; value Range.
    Score,        ///< parseScore; value Score.
    Coord,        ///< parseCoord; value Coord.
    Label,        ///< parseLabel; value Coord.
    Move,         ///< parseMove; value RelativeMove.
    PercentRate,  ///< parsePercentRate; value double (0..1).
    UnitRate,     ///< parseUnitRate; value double (0..1).
    Double,       ///< parseDouble; value double.
    Duration,     ///< parseDuration; value std::chrono::milliseconds.
    Text          ///< Any text, kept as is; value std::string.
};

/// The typed value of a token; which alternative is used is fixed by its TokenKind.
using TokenValue = std::variant<std::int64_t, double, std::chrono::milliseconds, Range, Score,
                                Coord, RelativeMove, std::string>;

/// A typed token: the kind it was read as and its owned value, so it can live in an event.
struct Token {
    TokenKind  kind{TokenKind::Text};  ///< How `value` was read and how it is formatted.
    TokenValue value{std::string{}};   ///< Alternative given by `kind` (see TokenKind).

    /// Compares kind and value.
    bool operator==(const Token&) const = default;
};

/// Reads `text` as `kind` with the matching parse function; empty when that function rejects
/// it. Text never fails and keeps `text` unchanged (even when empty).
[[nodiscard]] std::optional<Token> parseToken(TokenKind kind, std::string_view text);

/// Formats `token` with the formatter of its kind; empty when the value's alternative does not
/// match the kind, or for a Label outside the label range.
[[nodiscard]] std::optional<std::string> formatToken(const Token& token);

/// One word of a line no shape matched, read by guessing (ADR-04 rules 4 and 6). The kind comes
/// from guessToken's fixed order, not from a declared slot type, so it is only a best guess.
struct GuessedToken {
    Token       token{};   ///< The guessed kind and its value.
    std::size_t column{};  ///< 0-based byte offset of the word in the line.
    std::size_t length{};  ///< Byte length of the word: line.substr(column, length) is its text.

    /// Compares token, column and length.
    bool operator==(const GuessedToken&) const = default;
};

/// Reads `text` by the fixed guess order Move (`x,y,c`), Coord (`x,y`), Int, Count (only with a
/// K, M, G or T suffix), Double, else Text; the first that accepts all of `text` wins. Never
/// fails.
[[nodiscard]] Token guessToken(std::string_view text);

/// Splits `line` at blanks (as splitLexemes does) and guesses each word, in line order.
[[nodiscard]] std::vector<GuessedToken> guessTokens(std::string_view line);

}  // namespace gomo::lex
