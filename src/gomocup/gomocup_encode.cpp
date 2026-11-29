#include "gomo/gomocup/gomocup_encode.hpp"

#include "gomo/core/command_port.hpp"
#include "gomo/core/token.hpp"

namespace gomo::encode {

std::optional<int> gomocupRuleId(const Rules& r) {
    if (r.opening == OpeningRule::FreeOpen) {
        switch (r.board) {
        case BoardRule::Freestyle: return 0;
        case BoardRule::Standard: return 1;
        case BoardRule::Renju: return 4;
        }
    }
    if (r.board == BoardRule::Freestyle) { return r.opening == OpeningRule::Swap1 ? 5 : 6; }
    return std::nullopt;
}

std::expected<std::vector<std::string>, EngineError> defaultGomocupRequest(
    const SearchRequest& request) {
    const Rules&    rules    = request.rules;
    const Position& position = request.position;
    const Limits&   limits   = request.limits;
    const auto      rule     = gomocupRuleId(rules);
    if (!rule || !rules.extensions.empty() || position.layout() != BoardLayout{}) {
        return std::unexpected(EngineError::Unsupported);
    }

    std::vector<std::string> lines;
    if (position.width() == position.height()) {
        lines.push_back("START " + lex::formatInt(position.width()));
    } else {
        lines.push_back("RECTSTART " + lex::formatInt(position.width()) + "," +
                        lex::formatInt(position.height()));
    }
    lines.push_back(formatSetter({.key = "rule", .value = std::int64_t{*rule}}));
    if (rules.maxMoves) {
        lines.push_back(formatSetter({.key = "max_moves", .value = std::int64_t{*rules.maxMoves}}));
    }
    if (limits.turnTime) {
        lines.push_back(
            formatSetter({.key = "timeout_turn", .value = std::int64_t{limits.turnTime->count()}}));
    }
    if (limits.matchTime) {
        lines.push_back(formatSetter(
            {.key = "timeout_match", .value = std::int64_t{limits.matchTime->count()}}));
    }
    if (limits.maxDepth) {
        lines.push_back(
            formatSetter({.key = "max_depth", .value = std::int64_t{*limits.maxDepth}}));
    }
    if (limits.maxNodes) {
        lines.push_back(formatSetter({.key = "max_node", .value = std::int64_t{*limits.maxNodes}}));
    }
    if (position.moves().empty()) {
        lines.push_back("BEGIN");
    } else {
        auto block = boardBlock("BOARD", position.moves());
        lines.insert(lines.end(), block.begin(), block.end());
    }
    return lines;
}

std::vector<std::string> boardBlock(std::string_view command, std::span<const Move> moves,
                                    std::span<const std::string> extra) {
    std::vector<std::string> lines;
    lines.reserve(moves.size() + extra.size() + 2);
    lines.emplace_back(command);
    // Same rule as Position::sideToMove: Black moves after an even number of moves.
    const Side mine = moves.size() % 2 == 0 ? Side::Black : Side::White;
    for (const Move& m : moves) {
        lines.push_back(lex::formatMove(
            lex::RelativeMove{m.coord, m.side == mine ? lex::Stone::Own : lex::Stone::Opponent}));
    }
    lines.insert(lines.end(), extra.begin(), extra.end());
    lines.emplace_back("DONE");
    return lines;
}

}  // namespace gomo::encode
