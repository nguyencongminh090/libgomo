#include "gomo/gomocup/gomocup_encode.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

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

EncodedRequest defaultGomocupRequest(const SearchRequest& request) {
    return gomocupRequestWithOptions(request, {});
}

EncodedRequest gomocupRequestWithOptions(const SearchRequest&        request,
                                         const profile::OptionTable& options) {
    const Position& position = request.position;
    if (!request.rules.extensions.empty() || position.layout() != BoardLayout{} ||
        !request.rootExclusions.empty() || request.multiPv != 1 ||
        request.minSecondMoveDistance != 0) {
        return std::unexpected(EngineError::Unsupported);
    }
    auto lines = gomocupSetupWithOptions(request, options);
    if (!lines) return lines;
    if (position.moves().empty()) {
        lines->push_back("BEGIN");
    } else {
        auto block = boardBlock("BOARD", position.moves());
        lines->insert(lines->end(), std::make_move_iterator(block.begin()),
                      std::make_move_iterator(block.end()));
    }
    return lines;
}

EncodedRequest gomocupLimitLines(const Limits& limits, const profile::OptionTable& options) {
    struct Setting {
        profile::LimitField         field;
        const char*                 legacyKey;
        std::optional<std::int64_t> value;
    };
    using enum profile::LimitField;
    const auto    milliseconds = [](std::chrono::milliseconds time) { return time.count(); };
    const Setting settings[]   = {
        {TurnTime, "timeout_turn", limits.turnTime.transform(milliseconds)},
        {MatchTime, "timeout_match", limits.matchTime.transform(milliseconds)},
        {MaxDepth, "max_depth", limits.maxDepth},
        {MaxNodes, "max_node", limits.maxNodes},
    };
    std::vector<std::string> lines;
    for (const auto& [field, key, value] : settings) {
        if (!value) continue;
        if (options.limitOptions.empty()) {
            lines.push_back(formatSetter({.key = key, .value = *value}));
            continue;
        }
        const auto mapped = options.limitOptions.find(field);
        if (mapped == options.limitOptions.end()) return std::unexpected(EngineError::Unsupported);
        const auto* option = options.find(mapped->second);
        if (!option || option->schema.name == kPvCountOption) {
            return std::unexpected(EngineError::Unsupported);
        }
        auto line = profile::optionLine(*option, *value);
        if (!line) return std::unexpected(EngineError::Unsupported);
        lines.push_back(std::move(*line));
    }
    return lines;
}

EncodedRequest gomocupSetupLines(const SearchRequest& request) {
    return gomocupSetupWithOptions(request, {});
}

EncodedRequest gomocupSetupWithOptions(const SearchRequest&        request,
                                       const profile::OptionTable& options) {
    const Rules&       rules    = request.rules;
    const Position&    position = request.position;
    const BoardLayout& layout   = position.layout();
    const auto         rule     = gomocupRuleId(rules);
    if (!rule) return std::unexpected(EngineError::Unsupported);
    auto limitLines = gomocupLimitLines(request.limits, options);
    if (!limitLines) return limitLines;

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
    lines.insert(lines.end(), std::make_move_iterator(limitLines->begin()),
                 std::make_move_iterator(limitLines->end()));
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
