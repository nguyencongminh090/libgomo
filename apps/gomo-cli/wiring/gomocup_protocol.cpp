#include "wiring/gomocup_protocol.hpp"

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
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/parse/shape_parser.hpp"

namespace gomo::cli {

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

EncodedRequest encodeGomocupRequest(const SearchRequest& request) {
    const BoardLayout& layout = request.position.layout();
    if (layout == BoardLayout{} && request.rules.extensions.empty()) {
        return encode::defaultGomocupRequest(request);
    }
    auto lines = gomocupSetupLines(request);
    if (!lines) return lines;
    const auto walls = wallLines(layout);
    if (request.position.moves().empty() && walls.empty()) {
        lines->emplace_back("BEGIN");
    } else {
        auto block = encode::boardBlock("BOARD", request.position.moves(), walls);
        lines->insert(lines->end(), block.begin(), block.end());
    }
    return lines;
}

SearchEvent parseAboutLine(std::string_view line) {
    if (!line.starts_with("name=\"")) return UnparsedEvent{std::string{line}};
    CustomEvent      about{.tag = "about"};
    std::string_view rest = line;
    while (!rest.empty()) {
        const auto eq = rest.find("=\"");
        if (eq == std::string_view::npos || eq == 0) return UnparsedEvent{std::string{line}};
        const auto close = rest.find('"', eq + 2);
        if (close == std::string_view::npos) return UnparsedEvent{std::string{line}};
        about.fields.emplace_back(std::string{rest.substr(0, eq)},
                                  std::string{rest.substr(eq + 2, close - eq - 2)});
        rest.remove_prefix(close + 1);
        if (rest.starts_with(", ")) {
            rest.remove_prefix(2);
        } else if (!rest.empty()) {
            return UnparsedEvent{std::string{line}};
        }
    }
    return about;
}

parse::LineParser gomocupLineParser(parse::LineParser extra) {
    return parse::chainParsers(std::move(extra),
                               parse::chainParsers(parseAboutLine, parse::parseGomocupLine));
}

std::expected<Command, EngineError> GomocupProtocol::analyze(
    const SearchRequest& request, std::span<const Coord> candidates) const {
    auto lines = gomocupSetupLines(request);
    if (!lines) return std::unexpected(lines.error());
    // YXBOARD only sets the position: BOARD would start a search whose move ends the Until.
    auto block = encode::boardBlock("YXBOARD", request.position.moves(),
                                    wallLines(request.position.layout()));
    lines->insert(lines->end(), block.begin(), block.end());
    lines->emplace_back("YXANALZ");
    Command command{.lines = std::move(*lines), .terminator = "DONE"};
    for (Coord c : candidates) command.block.emplace_back(c);
    command.completion = Command::Until{[this](const SearchEvent& e) {
        return isTerminal(e) || analysisEnd(e) != AnalysisEnd::None;
    }};
    return command;
}

AnalysisEnd GomocupProtocol::analysisEnd(const SearchEvent& event) const {
    if (!isErrorReply(event)) return AnalysisEnd::None;
    // The reply carries the whole ERROR line (GomocupEngine); a trailing blank is tolerated.
    std::string_view text = std::get<MessageEvent>(event).text;
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    // AUD-08 YXANALZ: Rapfi V2 analyzeMoves, V3 runProtocol's unknown-command branch.
    if (text == "ERROR No valid analyze move") return AnalysisEnd::NoValidMove;
    if (text == "ERROR Unknown command: YXANALZ") return AnalysisEnd::Unsupported;
    return AnalysisEnd::None;
}

Command GomocupProtocol::about() const {
    return Command{.name = "ABOUT", .completion = Command::Until{[this](const SearchEvent& e) {
                                        return isTerminal(e) || isErrorReply(e) || isNudgeReply(e);
                                    }}};
}

bool GomocupProtocol::isNudgeReply(const SearchEvent& event) const {
    const auto* custom = std::get_if<CustomEvent>(&event);
    return custom && custom->tag == "about";
}

bool GomocupProtocol::isErrorReply(const SearchEvent& event) const {
    const auto* message = std::get_if<MessageEvent>(&event);
    return message && message->text.starts_with("ERROR");
}

bool GomocupProtocol::supports(const Rules& rules) const {
    return encode::gomocupRuleId(rules).has_value();
}

}  // namespace gomo::cli

namespace gomo::cli {

namespace {

// A parse rule matching any sample is dropped at load with an error (wording pinned by
// cli09_rules); tier 1 of extensionLineParser guards these lines at run time (ADR-04 rule 3).
constexpr std::string_view kTerminalSamples[] = {
    "7,7",
    "0,0",
    "14,14",
    "19,19",
    "SWAP",
    "ERROR",
    "ERROR Unknown command: YXVCF",
    "ERROR No valid analyze move",
    R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")"};

}  // namespace

std::span<const std::string_view> gomocupTerminalSamples() { return kTerminalSamples; }

std::vector<ExtError> checkGomocupParseRules(std::vector<ExtParseRule>& rules) {
    std::vector<ExtError> errors;
    std::erase_if(rules, [&](const ExtParseRule& rule) {
        for (std::string_view line : kTerminalSamples) {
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

std::expected<Command, EngineError> GomocupProtocol::extension(const ExtCommandDef&   def,
                                                               std::span<const Value> args,
                                                               const SearchRequest& request) const {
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

}  // namespace gomo::cli
