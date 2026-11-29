// Frozen copy of gomo-cli wiring/gomocup_protocol.cpp's extension parts before EP-06 (test
// oracle, never edited). GomocupProtocol::extension became the free function gomocupExtension.
#include "gomocup_protocol.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gomo/core/command_port.hpp"
#include "gomo/core/line_shape.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/parse/shape_parser.hpp"
#include "wiring/gomocup_protocol.hpp"

namespace gomo::cli::legacy_ext {

namespace {

// Walls travel in the position block as `x,y,3`, like the owner-approved encoder sketch
// (tests/gomocup/gomocup_encode_test.cpp, fakeRapfi).
std::vector<std::string> wallLines(const BoardLayout& layout) {
    std::vector<std::string> walls;
    for (Coord c : layout.blocked) walls.push_back(format(c) + ",3");
    return walls;
}

}  // namespace

EncodedRequest gomocupSetupLines(const SearchRequest& request) {
    const Rules&       rules    = request.rules;
    const Position&    position = request.position;
    const Limits&      limits   = request.limits;
    const BoardLayout& layout   = position.layout();
    const auto         rule     = encode::gomocupRuleId(rules);
    if (!rule) return std::unexpected(EngineError::Unsupported);

    std::vector<std::string> lines;
    if (position.width() == position.height()) {
        lines.push_back("START " + std::to_string(position.width()));
    } else {
        lines.push_back("RECTSTART " + std::to_string(position.width()) + "," +
                        std::to_string(position.height()));
    }
    // Settings go through formatSetter like the library encoders (GRAM-09), so app and library
    // format a value the same way.
    const auto info = [&lines](std::string key, Value value) {
        lines.push_back(formatSetter({.key = std::move(key), .value = std::move(value)}));
    };
    info("rule", std::int64_t{*rule});
    if (rules.maxMoves) info("max_moves", std::int64_t{*rules.maxMoves});
    if (limits.turnTime) info("timeout_turn", std::int64_t{limits.turnTime->count()});
    if (limits.matchTime) info("timeout_match", std::int64_t{limits.matchTime->count()});
    if (limits.maxDepth) info("max_depth", std::int64_t{*limits.maxDepth});
    if (limits.maxNodes) info("max_node", std::int64_t{*limits.maxNodes});
    // Extension keys after START (owner answer: `INFO <key> <value>`), rules before layout.
    for (const auto& [key, value] : rules.extensions) info(key, value);
    for (const auto& [key, value] : layout.extensions) info(key, value);
    for (Coord c : layout.blocked) info("WALL", c);
    if (layout.torus) info("TORUS", std::int64_t{1});
    for (const auto& [a, b] : layout.portals) info("YXPORTAL", std::vector<Coord>{a, b});
    return lines;
}

// The samples live in gomo_gomocup (EP-04); this list and the library check stay one list.
std::span<const std::string_view> gomocupTerminalSamples() {
    return gomo::gomocupTerminalSamples();
}

std::vector<ExtError> checkGomocupParseRules(std::vector<ExtParseRule>& rules) {
    std::vector<ExtError> errors;
    std::erase_if(rules, [&](const ExtParseRule& rule) {
        for (std::string_view line : gomo::gomocupTerminalSamples()) {
            if (!std::regex_search(line.begin(), line.end(), *rule.regex)) continue;
            errors.push_back(ExtError{rule.source, "parse rule '" + rule.tag +
                                                       "' matches the Gomocup line '" +
                                                       std::string(line) +
                                                       "' (a rule may not claim moves, SWAP, "
                                                       "ERROR or the ABOUT reply)"});
            return true;
        }
        return false;
    });
    return errors;
}

parse::LineParser extensionLineParser(std::vector<ExtParseRule> rules) {
    if (rules.empty()) return {};
    using grammar::Tier;
    grammar::ShapeSet shapes;
    // ShapeSet::add skips any rejected shape.
    static_cast<void>(shapes.add(Tier::Terminal,
                                 parse::parserShape("gomocup-terminal", [](std::string_view line) {
                                     auto event = parse::parseGomocupLine(line);
                                     if (isTerminal(event)) return event;
                                     return SearchEvent{UnparsedEvent{std::string{line}}};
                                 })));
    // Keep ABOUT in tier 1 to preserve the reply used by identify() and the stop nudge.
    static_cast<void>(shapes.add(Tier::Terminal, parse::parserShape("about", parseAboutLine)));
    for (const ExtParseRule& rule : rules) {
        grammar::LineMatcher matcher = [rule](std::string_view line) -> std::optional<SearchEvent> {
            std::match_results<std::string_view::const_iterator> match;
            if (!std::regex_search(line.begin(), line.end(), match, *rule.regex)) {
                return std::nullopt;
            }
            CustomEvent event{.tag = rule.tag};
            for (std::size_t i = 0; i < rule.fields.size(); ++i) {
                const auto& group = match[i + 1];
                // An optional group that took no part becomes an empty string field.
                auto value =
                    fieldValue(rule.fields[i].type, std::string_view{group.first, group.second});
                if (!value) return std::nullopt;
                event.fields.emplace_back(rule.fields[i].name, std::move(*value));
            }
            return event;
        };
        static_cast<void>(
            shapes.add(Tier::User, grammar::customShape(rule.tag, std::move(matcher))));
    }
    // Immutable after this point: the reader threads of every stack share it.
    auto shared = std::make_shared<const grammar::ShapeSet>(std::move(shapes));
    return [shared](std::string_view line) {
        auto result = shared->match(line);
        if (result.tier == Tier::Terminal) return SearchEvent{UnparsedEvent{std::string{line}}};
        return std::move(result.event);
    };
}

std::expected<Command, EngineError> gomocupExtension(const ExtCommandDef&   def,
                                                     std::span<const Value> args,
                                                     const SearchRequest&   request) {
    std::vector<std::string> lines;
    const auto               walls = wallLines(request.position.layout());
    if (def.setupPosition) {
        auto setup = gomocupSetupLines(request);
        if (!setup) return std::unexpected(setup.error());
        lines = std::move(*setup);
        // YXBOARD sets the position without a search, as for YXANALZ.
        auto block = encode::boardBlock("YXBOARD", request.position.moves(), walls);
        lines.insert(lines.end(), block.begin(), block.end());
    }
    std::string head = def.head;
    for (const Value& arg : args) head += " " + format(arg);
    lines.push_back(std::move(head));
    if (def.blockPosition) {
        // boardBlock's own head and DONE are dropped: the definition names its terminator.
        const auto block = encode::boardBlock("", request.position.moves(), walls);
        lines.insert(lines.end(), block.begin() + 1, block.end() - 1);
    }
    if (def.terminator) lines.push_back(*def.terminator);
    return Command{.lines = std::move(lines)};
}

}  // namespace gomo::cli::legacy_ext
