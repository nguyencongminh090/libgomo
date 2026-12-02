// Frozen copy of the encoders and format(Value) before GRAM-09 (test oracle).
#include "legacy_encoders.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>

#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/parse/gtp_parser.hpp"

namespace gomo::legacy {
namespace {

std::string formatCoord(const Coord& c) { return std::format("{},{}", c.x, c.y); }

std::string formatMove(const Move& m) {
    return std::format("{},{},{}", m.coord.x, m.coord.y, m.side == Side::Black ? 1 : 2);
}

template <typename T, typename F> std::string joinSpaced(const std::vector<T>& items, F formatOne) {
    std::string out;
    for (const T& item : items) {
        if (!out.empty()) out += ' ';
        out += formatOne(item);
    }
    return out;
}

}  // namespace

std::string format(const Value& value) {
    struct Visitor {
        std::string operator()(bool v) const { return v ? "1" : "0"; }
        std::string operator()(std::int64_t v) const { return std::to_string(v); }
        std::string operator()(double v) const { return std::format("{}", v); }
        std::string operator()(const std::string& v) const { return v; }
        std::string operator()(const Coord& v) const { return formatCoord(v); }
        std::string operator()(const Move& v) const { return formatMove(v); }
        std::string operator()(const std::vector<Coord>& v) const {
            return joinSpaced(v, formatCoord);
        }
        std::string operator()(const std::vector<Move>& v) const {
            return joinSpaced(v, formatMove);
        }
        std::string operator()(const Score&) const {
            throw std::logic_error("legacy format predates typed score values");
        }
    };
    return std::visit(Visitor{}, value);
}

std::expected<std::vector<std::string>, EngineError> defaultGomocupRequest(
    const SearchRequest& request) {
    const Rules&    rules    = request.rules;
    const Position& position = request.position;
    const Limits&   limits   = request.limits;
    const auto      rule     = encode::gomocupRuleId(rules);
    if (!rule || !rules.extensions.empty() || position.layout() != BoardLayout{}) {
        return std::unexpected(EngineError::Unsupported);
    }

    std::vector<std::string> lines;
    if (position.width() == position.height()) {
        lines.push_back("START " + std::to_string(position.width()));
    } else {
        lines.push_back("RECTSTART " + std::to_string(position.width()) + "," +
                        std::to_string(position.height()));
    }
    lines.push_back("INFO rule " + std::to_string(*rule));
    if (rules.maxMoves) lines.push_back("INFO max_moves " + std::to_string(*rules.maxMoves));
    if (limits.turnTime) {
        lines.push_back("INFO timeout_turn " + std::to_string(limits.turnTime->count()));
    }
    if (limits.matchTime) {
        lines.push_back("INFO timeout_match " + std::to_string(limits.matchTime->count()));
    }
    if (limits.maxDepth) lines.push_back("INFO max_depth " + std::to_string(*limits.maxDepth));
    if (limits.maxNodes) lines.push_back("INFO max_node " + std::to_string(*limits.maxNodes));
    if (position.moves().empty()) {
        lines.push_back("BEGIN");
    } else {
        auto block = legacy::boardBlock("BOARD", position.moves());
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
        lines.push_back(std::to_string(m.coord.x) + "," + std::to_string(m.coord.y) + "," +
                        (m.side == mine ? "1" : "2"));
    }
    lines.insert(lines.end(), extra.begin(), extra.end());
    lines.emplace_back("DONE");
    return lines;
}

namespace {

const char* basicRule(BoardRule r) {
    switch (r) {
    case BoardRule::Freestyle: return "FREESTYLE";
    case BoardRule::Standard: return "STANDARD";
    case BoardRule::Renju: return "RENJU";
    }
    return nullptr;
}

const char* color(Side s) { return s == Side::Black ? "B" : "W"; }

}  // namespace

EncodedRequest defaultGtpRequest(const SearchRequest&                     request,
                                 std::optional<std::chrono::milliseconds> analyzeInterval) {
    const Rules&    rules    = request.rules;
    const Position& position = request.position;
    const Limits&   limits   = request.limits;
    const auto*     rule     = basicRule(rules.board);
    if (!rule || rules.opening != OpeningRule::FreeOpen || !rules.extensions.empty() ||
        position.layout() != BoardLayout{} || limits.matchTime || limits.maxDepth) {
        return std::unexpected(EngineError::Unsupported);
    }

    std::vector<std::string> commands;
    commands.push_back(std::format("boardsize {} {}", position.width(), position.height()));
    commands.push_back("clear_board");
    commands.push_back(rule);
    if (rules.maxMoves) commands.push_back(std::format("maxmoves {}", *rules.maxMoves));
    if (limits.turnTime) {
        const auto ms = limits.turnTime->count();
        commands.push_back(std::format("kata-set-param maxTime {}.{:03}", ms / 1000, ms % 1000));
    }
    if (limits.maxNodes) {
        commands.push_back(std::format("kata-set-param maxVisits {}", *limits.maxNodes));
    }
    for (const Move& m : position.moves()) {
        auto vertex = parse::formatGtpVertex(m.coord, position.width(), position.height());
        if (!vertex) return std::unexpected(EngineError::Unsupported);
        commands.push_back(std::format("play {} {}", color(m.side), *vertex));
    }
    if (analyzeInterval) {
        const auto cs = std::max<std::int64_t>(1, analyzeInterval->count() / 10);
        commands.push_back(
            std::format("kata-genmove_analyze {} interval {}", color(position.sideToMove()), cs));
    } else {
        commands.push_back(std::format("genmove {}", color(position.sideToMove())));
    }
    return commands;
}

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
    lines.push_back("START " + std::to_string(position.width()));
    lines.push_back(ruleCommand(rules.board));
    if (rules.maxMoves) lines.push_back("maxmoves " + std::to_string(*rules.maxMoves));
    if (limits.turnTime) {
        lines.push_back("INFO timeout_turn " + std::to_string(limits.turnTime->count()));
    }
    if (limits.maxNodes) {
        lines.push_back("kata-set-param maxVisits " + std::to_string(*limits.maxNodes));
    }
    // BOARD alternates colours from Black and ignores any third field; an empty list is the
    // empty board.
    lines.push_back("BOARD");
    for (const Move& m : position.moves()) {
        lines.push_back(std::to_string(m.coord.x) + "," + std::to_string(m.coord.y));
    }
    lines.push_back("DONE");
    return lines;
}

}  // namespace gomo::legacy
