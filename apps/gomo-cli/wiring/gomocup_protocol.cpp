#include "wiring/gomocup_protocol.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gomo/core/command_port.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/parse/gomocup_parser.hpp"

namespace gomo::cli {

EncodedRequest encodeGomocupRequest(const SearchRequest& request) {
    const BoardLayout& layout = request.position.layout();
    if (layout == BoardLayout{} && request.rules.extensions.empty()) {
        return encode::defaultGomocupRequest(request);
    }
    auto lines = encode::gomocupSetupLines(request);
    if (!lines) return lines;
    const auto walls = encode::gomocupWallLines(layout);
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
    auto lines = encode::gomocupSetupLines(request);
    if (!lines) return std::unexpected(lines.error());
    // YXBOARD only sets the position: BOARD would start a search whose move ends the Until.
    auto block = encode::boardBlock("YXBOARD", request.position.moves(),
                                    encode::gomocupWallLines(request.position.layout()));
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

std::expected<parse::LineParser, std::string> gomocupExtensionParser(
    const profile::Profile& profile) {
    // The ABOUT reply is guarded like a terminal line: identify() and the stop nudge wait for it.
    return gomocupProfileParser(profile, parseAboutLine);
}

std::expected<GomocupFrames, std::string> gomocupExtensionFrames(const profile::Profile& profile) {
    return gomocupProfileFrames(profile, parseAboutLine);
}

std::expected<Command, EngineError> GomocupProtocol::extension(const profile::CommandDef& def,
                                                               std::span<const Value>     args,
                                                               const SearchRequest& request) const {
    return encode::profileCommand(def, args, request);
}

}  // namespace gomo::cli
