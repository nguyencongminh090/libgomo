#pragma once

#include <string_view>

#include "gomo/core/search_event.hpp"

namespace gomo::parse {

/// Turns one line an engine printed into a neutral event. Pure and total: it never throws and
/// never drops text; free text after MESSAGE comes back as MessageEvent; a line it cannot
/// classify comes back as UnparsedEvent holding the line and its guessed tokens.
/// Matches a built-in shape set (ADR-04): the move, SWAP and ERROR are terminal shapes, the
/// MESSAGE forms built-in ones. Safe to call from several reader threads at once.
/// Coordinates are 0-based like Coord; the caller (the adapter) checks them against the board size.
[[nodiscard]] SearchEvent parseGomocupLine(std::string_view line);

}  // namespace gomo::parse
