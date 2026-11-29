// KataGomo `gom` mode wiring for gomo-cli (wiring layer): ProtocolCommands implementation and
// console line classifier for KataGomoEngine.
#pragma once

#include <span>
#include <string_view>

#include "core/protocol.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/parse/line_parser.hpp"

namespace gomo::cli {

/// Returns the LineParser for KataGomoEngine and RawLogTransport: `extra` then parseGomocupLine.
[[nodiscard]] parse::LineParser katagomoLineParser(parse::LineParser extra = {});

/// KataGomo `gom` mode commands and capability checks for the session.
class KataGomoProtocol final : public ProtocolCommands {
  public:
    /// Always returns Unsupported: KataGomo `gom` mode has no YXANALZ command.
    [[nodiscard]] std::expected<Command, EngineError> analyze(
        const SearchRequest& request, std::span<const Coord> candidates) const override;
    /// Always returns AnalysisEnd::None.
    [[nodiscard]] AnalysisEnd analysisEnd(const SearchEvent& event) const override;
    /// Returns a Command::None placeholder (KataGomo `gom` mode has no ABOUT reply).
    [[nodiscard]] Command about() const override;
    /// Empty: KataGomo `gom` mode has no nudge command.
    [[nodiscard]] std::string_view nudgeLine() const override { return ""; }
    /// Always false.
    [[nodiscard]] bool isNudgeReply(const SearchEvent& event) const override;
    /// Always false: KataGomoEngine turns `ERROR` lines into ErrorEvents directly.
    [[nodiscard]] bool isErrorReply(const SearchEvent& event) const override;
    /// True for valid rules with free opening and empty extensions (matching KataGomoEngine).
    [[nodiscard]] bool supports(const Rules& rules) const override;
};

}  // namespace gomo::cli
