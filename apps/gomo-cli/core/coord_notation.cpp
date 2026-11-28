#include "core/coord_notation.hpp"

#include <charconv>

#include "gomo/core/position.hpp"

namespace gomo::cli {

namespace {

constexpr int kMax = Position::kMaxSide;

bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }
bool isLetter(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// Unsigned decimal with no sign; -1 when malformed or above `limit`.
int parseBounded(std::string_view text, int limit) noexcept {
    if (text.empty()) return -1;
    for (char c : text) {
        if (!isDigit(c)) return -1;
    }
    int value      = 0;
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size() || value > limit) return -1;
    return value;
}

std::expected<CoordSpec, std::string> parseXy(std::string_view text, std::size_t comma) {
    const int x = parseBounded(text.substr(0, comma), kMax - 1);
    const int y = parseBounded(text.substr(comma + 1), kMax - 1);
    if (x < 0 || y < 0) {
        return std::unexpected("bad coordinate '" + std::string(text) + "' (x,y: 0.." +
                               std::to_string(kMax - 1) + ")");
    }
    return CoordSpec{CoordSpec::Form::Xy, x, y};
}

}  // namespace

std::expected<CoordSpec, std::string> parseCoordSpec(std::string_view text) {
    if (const auto comma = text.find(','); comma != std::string_view::npos) {
        return parseXy(text, comma);
    }
    const auto bad = [&] {
        return std::unexpected("bad coordinate '" + std::string(text) + "' (use h8 or x,y)");
    };
    std::size_t i = 0;
    // Bijective base 26: a=1 .. z=26, aa=27; capped early so long input cannot overflow.
    int column = 0;
    for (; i < text.size() && isLetter(text[i]); ++i) {
        const char lower = static_cast<char>(text[i] | 0x20);
        column           = column * 26 + (lower - 'a' + 1);
        if (column > kMax) return bad();
    }
    if (i == 0) return bad();
    const int row = parseBounded(text.substr(i), kMax);
    if (row < 1) return bad();
    return CoordSpec{CoordSpec::Form::Letter, column - 1, row};
}

Coord resolve(const CoordSpec& spec, int boardHeight) noexcept {
    if (spec.form == CoordSpec::Form::Xy) return Coord{spec.column, spec.row};
    return Coord{spec.column, boardHeight - spec.row};
}

std::expected<Coord, std::string> parseCoord(std::string_view text, int boardHeight) {
    return parseCoordSpec(text).transform(
        [&](const CoordSpec& spec) { return resolve(spec, boardHeight); });
}

std::string columnLetters(int column) {
    std::string letters;
    for (int n = column + 1; n > 0; n = (n - 1) / 26) {
        letters.insert(letters.begin(), static_cast<char>('a' + (n - 1) % 26));
    }
    return letters;
}

std::string formatLetter(Coord coord, int boardHeight) {
    return columnLetters(coord.x) + std::to_string(boardHeight - coord.y);
}

std::string formatXy(Coord coord) {
    return std::to_string(coord.x) + ',' + std::to_string(coord.y);
}

}  // namespace gomo::cli
