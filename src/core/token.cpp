#include "gomo/core/token.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <string>

namespace gomo::lex {
namespace {

constexpr std::string_view kBlanks   = " \t\r\n";
constexpr std::string_view kDigits   = "0123456789";
constexpr std::int64_t     kMaxCount = 9'000'000'000'000'000'000;

// Reads a complete decimal number with no leading or trailing blanks.
template <typename T> std::optional<T> parseNumber(std::string_view text) {
    if (text.empty()) return std::nullopt;
    T          value{};
    const auto end           = text.data() + text.size();
    const auto [next, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || next != end) return std::nullopt;
    return value;
}

// Reads an unsigned finite rate on the caller's scale.
std::optional<double> parseRate(std::string_view text, double limit) {
    if (text.starts_with('-')) return std::nullopt;
    const auto value = parseNumber<double>(text);
    if (!value || !std::isfinite(*value) || *value < 0.0 || *value > limit) return std::nullopt;
    return value;
}

// Attaches the requested kind when the parser returned a value.
template <typename T> std::optional<Token> wrapToken(TokenKind kind, std::optional<T> value) {
    if (!value) return std::nullopt;
    return Token{kind, *value};
}

// Calls the formatter only when the value holds the expected alternative.
template <typename T, typename Formatter>
std::optional<std::string> formatAs(const TokenValue& value, Formatter formatter) {
    if (const auto* typed = std::get_if<T>(&value)) return formatter(*typed);
    return std::nullopt;
}

}  // namespace

std::vector<Lexeme> splitLexemes(std::string_view line, std::string_view separators) {
    const auto isSeparator = [separators](char c) {
        return kBlanks.contains(c) || separators.contains(c);
    };
    std::vector<Lexeme> lexemes;
    std::size_t         column = 0;
    while (column < line.size()) {
        while (column < line.size() && isSeparator(line[column])) ++column;
        const auto start = column;
        while (column < line.size() && !isSeparator(line[column])) ++column;
        if (column != start) lexemes.push_back({line.substr(start, column - start), start});
    }
    return lexemes;
}

std::vector<Lexeme> splitFields(std::string_view line, std::string_view delimiter) {
    std::vector<Lexeme> fields;
    std::size_t         column = 0;
    while (true) {
        const auto end = delimiter.empty() ? std::string_view::npos : line.find(delimiter, column);
        const auto field = line.substr(column, end == std::string_view::npos ? end : end - column);
        const auto first = field.find_first_not_of(kBlanks);
        const auto start = first == std::string_view::npos ? field.size() : first;
        fields.push_back({restOfLine(field, start), column + start});
        if (end == std::string_view::npos) return fields;
        column = end + delimiter.size();
    }
}

std::string_view restOfLine(std::string_view line, std::size_t column) {
    if (column >= line.size()) return {};
    const auto last = line.find_last_not_of(kBlanks);
    if (last == std::string_view::npos || last < column) return {};
    return line.substr(column, last - column + 1);
}

std::optional<std::int64_t> parseInt(std::string_view text) {
    return parseNumber<std::int64_t>(text);
}

std::optional<int> parseNatural(std::string_view text) {
    if (text.starts_with('-')) return std::nullopt;
    return parseNumber<int>(text);
}

std::optional<std::int64_t> parseCount(std::string_view text) {
    if (text.empty()) return std::nullopt;
    double scale = 1.0;
    switch (text.back()) {
    case 'K': scale = 1e3; break;
    case 'M': scale = 1e6; break;
    case 'G': scale = 1e9; break;
    case 'T': scale = 1e12; break;
    default: break;
    }
    if (scale != 1.0) {
        text.remove_suffix(1);
    } else if (text.find_first_not_of(kDigits) == std::string_view::npos) {
        const auto count = parseInt(text);
        return count && *count <= kMaxCount ? count : std::nullopt;
    }

    const auto value = parseNumber<double>(text);
    if (!value || !std::isfinite(*value) || *value < 0.0) return std::nullopt;
    const double scaled = *value * scale;
    if (scaled > static_cast<double>(kMaxCount)) return std::nullopt;
    return static_cast<std::int64_t>(std::llround(scaled));
}

std::optional<Range> parseRange(std::string_view text) {
    const auto dash = text.find('-');
    const auto low  = parseNatural(text.substr(0, dash));
    if (!low) return std::nullopt;
    if (dash == std::string_view::npos) return Range{*low, std::nullopt};
    const auto high = parseNatural(text.substr(dash + 1));
    if (!high) return std::nullopt;
    return Range{*low, high};
}

std::optional<Score> parseScore(std::string_view text) {
    if (text.starts_with("+M") || text.starts_with("-M")) {
        const auto rest = text.substr(2);
        if (rest == "*") {
            return Score{text.front() == '+' ? Score::Kind::MateUnknown : Score::Kind::MatedUnknown,
                         0};
        }
        const auto distance = parseNatural(rest);
        if (!distance) return std::nullopt;
        return Score{text.front() == '+' ? Score::Kind::MateIn : Score::Kind::MatedIn, *distance};
    }
    if (const auto eval = parseNumber<int>(text)) return Score{Score::Kind::Eval, *eval};
    return std::nullopt;
}

std::optional<Coord> parseCoord(std::string_view text) {
    const auto comma = text.find(',');
    if (comma == std::string_view::npos) return std::nullopt;
    const auto x = parseNatural(text.substr(0, comma));
    const auto y = parseNatural(text.substr(comma + 1));
    if (!x || !y) return std::nullopt;
    return Coord{*x, *y};
}

std::optional<Coord> parseLabel(std::string_view text) {
    if (text.size() < 2 || text.front() < 'A' || text.front() > 'Z') return std::nullopt;
    const auto row = parseNatural(text.substr(1));
    if (!row || *row == 0) return std::nullopt;
    return Coord{static_cast<int>(text.front() - 'A'), *row - 1};
}

std::optional<RelativeMove> parseMove(std::string_view text) {
    const auto comma = text.rfind(',');
    if (comma == std::string_view::npos || text.size() - comma != 2) return std::nullopt;
    const char colour = text.back();
    if (colour < '1' || colour > '3') return std::nullopt;
    const auto coord = parseCoord(text.substr(0, comma));
    if (!coord) return std::nullopt;
    return RelativeMove{*coord, static_cast<Stone>(colour - '0')};
}

std::optional<double> parsePercentRate(std::string_view text) {
    if (const auto value = parseRate(text, 100.0)) return *value / 100.0;
    return std::nullopt;
}

std::optional<double> parseUnitRate(std::string_view text) { return parseRate(text, 1.0); }

std::optional<double> parseDouble(std::string_view text) {
    if (text.find_first_of(kDigits) == std::string_view::npos) return std::nullopt;
    return parseNumber<double>(text);
}

std::optional<std::chrono::milliseconds> parseDuration(std::string_view text) {
    struct Unit {
        std::string_view suffix;
        std::int64_t     milliseconds;
    };
    constexpr Unit units[] = {{"ms", 1}, {"min", 60'000}, {"s", 1000}, {"h", 3'600'000}};
    for (const auto& [suffix, milliseconds] : units) {
        if (text.size() <= suffix.size() || !text.ends_with(suffix)) continue;
        const auto count = parseNatural(text.substr(0, text.size() - suffix.size()));
        if (!count) return std::nullopt;
        return std::chrono::milliseconds{static_cast<std::int64_t>(*count) * milliseconds};
    }
    return std::nullopt;
}

std::string formatInt(std::int64_t value) { return std::to_string(value); }

std::string formatCount(std::int64_t count) { return formatInt(count); }

std::string formatRange(const Range& range) {
    if (range.high) return formatInt(range.low) + "-" + formatInt(*range.high);
    return formatInt(range.low);
}

std::string formatScore(const Score& score) {
    switch (score.kind) {
    case Score::Kind::Eval: return formatInt(score.value);
    case Score::Kind::MateIn: return std::string{"+M"} + formatInt(score.value);
    case Score::Kind::MatedIn: return std::string{"-M"} + formatInt(score.value);
    case Score::Kind::MateUnknown: return "+M*";
    case Score::Kind::MatedUnknown: return "-M*";
    }
    return formatInt(score.value);
}

std::string formatCoord(Coord coord) { return formatInt(coord.x) + "," + formatInt(coord.y); }

std::optional<std::string> formatLabel(Coord coord) {
    if (coord.x < 0 || coord.x > 25 || coord.y < 0 || coord.y == std::numeric_limits<int>::max()) {
        return std::nullopt;
    }
    return static_cast<char>('A' + coord.x) + formatInt(coord.y + 1);
}

std::string formatMove(const RelativeMove& move) {
    return formatCoord(move.coord) + "," + formatInt(static_cast<int>(move.stone));
}

std::string formatPercentRate(double rate) { return formatDouble(rate * 100.0); }

std::string formatUnitRate(double rate) { return formatDouble(rate); }

std::string formatDouble(double value) {
    // Shortest binary64 decimal needs at most 17 digits plus sign, point and exponent.
    char       buffer[32];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return {buffer, result.ptr};
}

std::string formatDuration(std::chrono::milliseconds duration) {
    return formatInt(duration.count()) + "ms";
}

std::optional<Token> parseToken(TokenKind kind, std::string_view text) {
    switch (kind) {
    case TokenKind::Int: return wrapToken(kind, parseInt(text));
    case TokenKind::Natural: return wrapToken<std::int64_t>(kind, parseNatural(text));
    case TokenKind::Count: return wrapToken(kind, parseCount(text));
    case TokenKind::Range: return wrapToken(kind, parseRange(text));
    case TokenKind::Score: return wrapToken(kind, parseScore(text));
    case TokenKind::Coord: return wrapToken(kind, parseCoord(text));
    case TokenKind::Label: return wrapToken(kind, parseLabel(text));
    case TokenKind::Move: return wrapToken(kind, parseMove(text));
    case TokenKind::PercentRate: return wrapToken(kind, parsePercentRate(text));
    case TokenKind::UnitRate: return wrapToken(kind, parseUnitRate(text));
    case TokenKind::Double: return wrapToken(kind, parseDouble(text));
    case TokenKind::Duration: return wrapToken(kind, parseDuration(text));
    case TokenKind::Text: return Token{kind, std::string{text}};
    }
    return std::nullopt;
}

std::optional<std::string> formatToken(const Token& token) {
    switch (token.kind) {
    case TokenKind::Int:
    case TokenKind::Natural: return formatAs<std::int64_t>(token.value, formatInt);
    case TokenKind::Count: return formatAs<std::int64_t>(token.value, formatCount);
    case TokenKind::Range: return formatAs<Range>(token.value, formatRange);
    case TokenKind::Score: return formatAs<Score>(token.value, formatScore);
    case TokenKind::Coord: return formatAs<Coord>(token.value, formatCoord);
    case TokenKind::Label: return formatAs<Coord>(token.value, formatLabel);
    case TokenKind::Move: return formatAs<RelativeMove>(token.value, formatMove);
    case TokenKind::PercentRate: return formatAs<double>(token.value, formatPercentRate);
    case TokenKind::UnitRate: return formatAs<double>(token.value, formatUnitRate);
    case TokenKind::Double: return formatAs<double>(token.value, formatDouble);
    case TokenKind::Duration:
        return formatAs<std::chrono::milliseconds>(token.value, formatDuration);
    case TokenKind::Text:
        if (const auto* text = std::get_if<std::string>(&token.value)) return *text;
        return std::nullopt;
    }
    return std::nullopt;
}

Token guessToken(std::string_view text) {
    // Fixed order (ADR-04 rule 6): the first reading that accepts the whole text wins.
    for (const TokenKind kind : {TokenKind::Move, TokenKind::Coord, TokenKind::Int}) {
        if (auto token = parseToken(kind, text)) return *token;
    }
    // Count only with a suffix: parseCount also rounds plain decimals such as 0.56.
    if (!text.empty() && std::string_view{"KMGT"}.find(text.back()) != std::string_view::npos) {
        if (auto token = parseToken(TokenKind::Count, text)) return *token;
    }
    if (auto token = parseToken(TokenKind::Double, text)) return *token;
    return Token{TokenKind::Text, std::string{text}};
}

std::vector<GuessedToken> guessTokens(std::string_view line) {
    std::vector<GuessedToken> tokens;
    for (const Lexeme& lexeme : splitLexemes(line)) {
        tokens.push_back(GuessedToken{guessToken(lexeme.text), lexeme.column, lexeme.text.size()});
    }
    return tokens;
}

}  // namespace gomo::lex
