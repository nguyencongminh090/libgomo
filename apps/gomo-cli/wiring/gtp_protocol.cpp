#include "wiring/gtp_protocol.hpp"

#include <string>
#include <utility>

#include "gomo/parse/gtp_parser.hpp"

namespace gomo::cli {

namespace {

SearchEvent classifyGtpLine(std::string_view line) {
    if (auto header = parse::parseGtpResponseHeader(line)) {
        if (!header->ok) return ErrorEvent{header->body};
        return MessageEvent{header->body};
    }
    if (line.starts_with("info ")) return InfoEvent{};
    return UnparsedEvent{std::string{line}};
}

}  // namespace

parse::LineParser gtpLogParser(parse::LineParser extra) {
    return parse::chainParsers(std::move(extra), classifyGtpLine);
}

std::expected<Command, EngineError> GtpProtocol::analyze(const SearchRequest&,
                                                         std::span<const Coord>) const {
    return std::unexpected(EngineError::Unsupported);
}

AnalysisEnd GtpProtocol::analysisEnd(const SearchEvent&) const { return AnalysisEnd::None; }

Command GtpProtocol::about() const {
    return Command{.name = "name", .completion = Command::None{}};
}

bool GtpProtocol::isNudgeReply(const SearchEvent&) const { return false; }

bool GtpProtocol::isErrorReply(const SearchEvent&) const { return false; }

bool GtpProtocol::supports(const Rules& rules) const {
    return validate(rules).has_value() && rules.opening == OpeningRule::FreeOpen &&
           rules.extensions.empty();
}

}  // namespace gomo::cli
