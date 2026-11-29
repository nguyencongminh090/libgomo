#include "gomo/katagomo/katagomo_encode.hpp"

#include <string>
#include <vector>

#include "gomo/core/command_port.hpp"
#include "gomo/core/token.hpp"

namespace gomo::encode {
namespace {

const char* ruleCommand(BoardRule r) {
    switch (r) {
    case BoardRule::Freestyle: return "FREESTYLE";
    case BoardRule::Standard: return "STANDARD";
    case BoardRule::Renju: return "RENJU";
    }
    return "FREESTYLE";
}

}  // namespace

EncodedRequest defaultKataGomoRequest(const SearchRequest& request) {
    const Rules&    rules    = request.rules;
    const Position& position = request.position;
    const Limits&   limits   = request.limits;
    if (rules.opening != OpeningRule::FreeOpen || !rules.extensions.empty() ||
        position.layout() != BoardLayout{} || position.width() != position.height() ||
        limits.matchTime || limits.maxDepth) {
        return std::unexpected(EngineError::Unsupported);
    }

    // START resets the board, so the settings follow it.
    std::vector<std::string> lines;
    lines.push_back("START " + lex::formatInt(position.width()));
    lines.push_back(ruleCommand(rules.board));
    if (rules.maxMoves) lines.push_back("maxmoves " + lex::formatInt(*rules.maxMoves));
    if (limits.turnTime) {
        lines.push_back(
            formatSetter({.key = "timeout_turn", .value = std::int64_t{limits.turnTime->count()}}));
    }
    if (limits.maxNodes) {
        lines.push_back(formatSetter({.verb = "kata-set-param",
                                      .key = "maxVisits",
                                      .value = std::int64_t{*limits.maxNodes}}));
    }
    // BOARD alternates colours from Black and ignores any third field; an empty list is the
    // empty board.
    lines.push_back("BOARD");
    for (const Move& m : position.moves()) {
        lines.push_back(lex::formatCoord(m.coord));
    }
    lines.push_back("DONE");
    return lines;
}

}  // namespace gomo::encode
