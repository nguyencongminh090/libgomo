#include "gomo/gomocup/gomocup_encode.hpp"

#include <algorithm>

#include "gomo/core/command_port.hpp"
#include "gomo/core/token.hpp"

namespace gomo::encode {

const BlockRule& gomocupBlocks() {
    static const BlockRule rule{{"BOARD", "YXBOARD", "SWAP2BOARD", "YXBLOCK"}, "DONE"};
    return rule;
}

std::vector<UnitRange> groupUnits(std::span<const std::string> lines, const BlockRule& rule) {
    std::vector<UnitRange> units;
    std::size_t            i = 0;
    while (i < lines.size()) {
        std::size_t end = i + 1;
        const bool  head =
            !rule.terminator.empty() && std::ranges::find(rule.heads, lines[i]) != rule.heads.end();
        if (head) {
            while (end < lines.size() && lines[end - 1] != rule.terminator) ++end;
        }
        units.push_back({i, end});
        i = end;
    }
    return units;
}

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

std::expected<std::vector<std::string>, EngineError> gomocupSetupLines(
    const SearchRequest& request) {
    const Rules&       rules    = request.rules;
    const Position&    position = request.position;
    const Limits&      limits   = request.limits;
    const BoardLayout& layout   = position.layout();
    const auto         rule     = gomocupRuleId(rules);
    if (!rule) return std::unexpected(EngineError::Unsupported);

    std::vector<std::string> lines;
    if (position.width() == position.height()) {
        lines.push_back("START " + lex::formatInt(position.width()));
    } else {
        lines.push_back("RECTSTART " + lex::formatInt(position.width()) + "," +
                        lex::formatInt(position.height()));
    }
    const auto info = [&lines](std::string key, Value value) {
        lines.push_back(formatSetter({.key = std::move(key), .value = std::move(value)}));
    };
    info("rule", std::int64_t{*rule});
    if (rules.maxMoves) info("max_moves", std::int64_t{*rules.maxMoves});
    if (limits.turnTime) info("timeout_turn", std::int64_t{limits.turnTime->count()});
    if (limits.matchTime) info("timeout_match", std::int64_t{limits.matchTime->count()});
    if (limits.maxDepth) info("max_depth", std::int64_t{*limits.maxDepth});
    if (limits.maxNodes) info("max_node", std::int64_t{*limits.maxNodes});
    // Extension keys after START (owner answer in CLI-09: `INFO <key> <value>`), rules
    // before layout.
    for (const auto& [key, value] : rules.extensions) info(key, value);
    for (const auto& [key, value] : layout.extensions) info(key, value);
    for (Coord c : layout.blocked) info("WALL", c);
    if (layout.torus) info("TORUS", std::int64_t{1});
    for (const auto& [a, b] : layout.portals) info("YXPORTAL", std::vector<Coord>{a, b});
    return lines;
}

std::vector<std::string> gomocupWallLines(const BoardLayout& layout) {
    std::vector<std::string> walls;
    walls.reserve(layout.blocked.size());
    for (Coord c : layout.blocked) walls.push_back(lex::formatCoord(c) + ",3");
    return walls;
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
