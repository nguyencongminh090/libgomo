// Coordinate notation of the command line (app core layer): `h8` letter form and `x,y` form.
// Owner answer 2026-11-28: letters include `i`, row 1 is the bottom row, `aa` follows `z`;
// `x,y` is 0-based with the origin top-left, as in the core and format(Coord).
#pragma once

#include <expected>
#include <string>
#include <string_view>

#include "gomo/core/coord.hpp"

namespace gomo::cli {

/// A coordinate as typed, before it is placed on a board. The letter form counts rows from the
/// bottom, so it needs the board height (resolve); the parser stays board-independent because a
/// script may change the board size between two commands.
struct CoordSpec {
    /// Which notation was typed.
    enum class Form {
        Letter,  ///< `h8`: column letters, then a 1-based row counted from the bottom.
        Xy       ///< `x,y`: 0-based, origin top-left.
    };

    Form form{Form::Xy};  ///< Notation used.
    int  column{};        ///< 0-based column in both forms.
    int  row{};           ///< Letter: 1-based row from the bottom. Xy: 0-based y from the top.

    /// Compares form, column and row.
    bool operator==(const CoordSpec&) const = default;
};

/// Parses `h8` (letters case-insensitive) or `x,y`. Rejects row 0, a missing part, signs,
/// trailing text and any value at or beyond Position::kMaxSide; the board itself is not checked.
/// The error text is a short message for the command line.
[[nodiscard]] std::expected<CoordSpec, std::string> parseCoordSpec(std::string_view text);

/// Places `spec` on a board with `boardHeight` rows. The result may be off the board; the game
/// checks it.
[[nodiscard]] Coord resolve(const CoordSpec& spec, int boardHeight) noexcept;

/// Parses `text` and resolves it on a board with `boardHeight` rows (parseCoordSpec, resolve).
[[nodiscard]] std::expected<Coord, std::string> parseCoord(std::string_view text, int boardHeight);

/// Returns the letters of a 0-based column: 0 is `a`, 8 is `i`, 25 is `z`, 26 is `aa`.
/// `column` must not be negative.
[[nodiscard]] std::string columnLetters(int column);

/// Formats `coord` in letter form on a board with `boardHeight` rows: (7,7) on 15 rows is `h8`.
/// `coord` must be on the board.
[[nodiscard]] std::string formatLetter(Coord coord, int boardHeight);

/// Formats `coord` as `x,y`.
[[nodiscard]] std::string formatXy(Coord coord);

}  // namespace gomo::cli
