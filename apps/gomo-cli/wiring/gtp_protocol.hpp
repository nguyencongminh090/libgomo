// GTP wiring for gomo-cli (wiring layer): ProtocolCommands implementation and console line
// classifier for GtpEngine. GTP CommandPort supports Command::None only and stop() is a no-op
// (docs/audit/AUD-02), so analyze() is Unsupported and about() uses Command::None.
#pragma once

#include <span>
#include <string_view>

#include "core/protocol.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/parse/line_parser.hpp"

namespace gomo::cli {

/// Returns a LineParser for RawLogTransport console classification over GTP output.
[[nodiscard]] parse::LineParser gtpLogParser(parse::LineParser extra = {});

/// GTP commands and capability checks for the session.
class GtpProtocol final : public ProtocolCommands {
  public:
    /// Always returns Unsupported: GTP has no restricted-candidate analysis command.
    [[nodiscard]] std::expected<Command, EngineError> analyze(
        const SearchRequest& request, std::span<const Coord> candidates) const override;
    /// Always returns AnalysisEnd::None.
    [[nodiscard]] AnalysisEnd analysisEnd(const SearchEvent& event) const override;
    /// Returns a Command::None placeholder (GTP CommandPort does not support Until).
    [[nodiscard]] Command about() const override;
    /// Empty: GTP has no Until commands to nudge.
    [[nodiscard]] std::string_view nudgeLine() const override { return ""; }
    /// Always false.
    [[nodiscard]] bool isNudgeReply(const SearchEvent& event) const override;
    /// Always false: GTP `?` replies become ErrorEvents directly in GtpEngine.
    [[nodiscard]] bool isErrorReply(const SearchEvent& event) const override;
    /// True for valid rules with free opening and empty extensions (matching GtpEngine).
    [[nodiscard]] bool supports(const Rules& rules) const override;
};

}  // namespace gomo::cli
