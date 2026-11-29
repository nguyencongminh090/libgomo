#include "wiring/katagomo_protocol.hpp"

#include <utility>

#include "gomo/parse/gomocup_parser.hpp"

namespace gomo::cli {

parse::LineParser katagomoLineParser(parse::LineParser extra) {
    return parse::chainParsers(std::move(extra), parse::parseGomocupLine);
}

std::expected<Command, EngineError> KataGomoProtocol::analyze(const SearchRequest&,
                                                              std::span<const Coord>) const {
    return std::unexpected(EngineError::Unsupported);
}

AnalysisEnd KataGomoProtocol::analysisEnd(const SearchEvent&) const { return AnalysisEnd::None; }

Command KataGomoProtocol::about() const {
    return Command{.name = "ABOUT", .completion = Command::None{}};
}

bool KataGomoProtocol::isNudgeReply(const SearchEvent&) const { return false; }

bool KataGomoProtocol::isErrorReply(const SearchEvent&) const { return false; }

bool KataGomoProtocol::supports(const Rules& rules) const {
    return validate(rules).has_value() && rules.opening == OpeningRule::FreeOpen &&
           rules.extensions.empty();
}

}  // namespace gomo::cli
