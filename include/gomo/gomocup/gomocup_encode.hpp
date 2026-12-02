#pragma once

// Gomocup line builders (adapter layer): the default search script and reusable blocks for
// custom RequestEncoders.

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/core/search_request.hpp"
#include "gomo/profile/options.hpp"

namespace gomo::encode {

/// Which lines of a flat script form one unit that must reach the engine in one write: a head line
/// up to and including the terminator line (`BOARD` ... `DONE`). Lines match exactly.
struct BlockRule {
    std::vector<std::string> heads{};       ///< Lines that open a block.
    std::string              terminator{};  ///< The line that closes it; empty: no blocks.
};

/// The Gomocup blocks: BOARD, YXBOARD, SWAP2BOARD and YXBLOCK, each closed by DONE.
[[nodiscard]] const BlockRule& gomocupBlocks();

/// A run of lines `[begin, end)` of a script that is written as one unit.
struct UnitRange {
    std::size_t begin{};
    std::size_t end{};
};

/// Splits `lines` into consecutive units: each block of `rule` (head to terminator, inclusive; a
/// block with no terminator runs to the end) is one unit, every other line is a unit of its own.
/// The ranges cover `lines` in order without gaps.
[[nodiscard]] std::vector<UnitRange> groupUnits(std::span<const std::string> lines,
                                                const BlockRule&             rule);

/// Gomocup `INFO rule` id of `rules`, ignoring extensions. Empty when Gomocup has no id for the
/// board and opening rule pair (Standard or Renju with a swap opening).
[[nodiscard]] std::optional<int> gomocupRuleId(const Rules& rules);

/// Builds the default Gomocup script: START n (RECTSTART w,h for a non-square board), INFO rule,
/// INFO max_moves, timeout_turn, timeout_match, max_depth, max_node, then BEGIN on an empty board
/// or a BOARD..DONE block.
/// An engine without RECTSTART prints ERROR, which does not end a search (GOMO-04), so the
/// search stays open until a DeadlineEngine fires. Rapfi's FLIPY_X coordinate mode swaps w and
/// h; that mode is not handled here.
/// Errors: Unsupported for rules without a Gomocup rule id, non-empty rules.extensions, a
/// non-default position layout or non-empty rootExclusions.
[[nodiscard]] std::expected<std::vector<std::string>, EngineError> defaultGomocupRequest(
    const SearchRequest& request);

/// Builds the default request using the profile's limit mappings when declared.
[[nodiscard]] EncodedRequest gomocupRequestWithOptions(const SearchRequest&        request,
                                                       const profile::OptionTable& options);

/// Encodes supplied limits in turnTime, matchTime, maxDepth, maxNodes order.
/// An empty mapping uses the traditional Gomocup INFO keys. Otherwise, a supplied limit with no
/// mapping or outside its option's type or range returns Unsupported.
[[nodiscard]] EncodedRequest gomocupLimitLines(const Limits&               limits,
                                               const profile::OptionTable& options);

/// Builds the setup lines of a position, without a search: START n (RECTSTART w,h), INFO rule,
/// the limits as in defaultGomocupRequest, then one `INFO <key> <value>` per rules extension and
/// per layout extension (in that order), `INFO WALL x,y` per blocked cell, `INFO TORUS 1` and
/// `INFO YXPORTAL x1,y1 x2,y2` per portal pair. No BEGIN, BOARD or YXBOARD block follows.
/// Errors: Unsupported for rules without a Gomocup rule id.
[[nodiscard]] std::expected<std::vector<std::string>, EngineError> gomocupSetupLines(
    const SearchRequest& request);

/// Builds the Gomocup setup with profile limit mappings. Returns Unsupported on an invalid limit.
[[nodiscard]] EncodedRequest gomocupSetupWithOptions(const SearchRequest&        request,
                                                     const profile::OptionTable& options);

/// The walls of `layout` as position-block lines `x,y,3`, for boardBlock's `extra`.
[[nodiscard]] std::vector<std::string> gomocupWallLines(const BoardLayout& layout);

/// Builds a position block: `command`, one `x,y,c` line per move, the `extra` lines as given
/// (e.g. walls `x,y,3`), then DONE. `c` is 1 for the side to move after these moves (the
/// engine's own stones; Black after an even count) and 2 for the other side.
[[nodiscard]] std::vector<std::string> boardBlock(std::string_view             command,
                                                  std::span<const Move>        moves,
                                                  std::span<const std::string> extra = {});

}  // namespace gomo::encode
