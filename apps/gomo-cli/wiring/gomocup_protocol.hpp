// Gomocup wiring for gomo-cli (wiring layer, planning gomo-cli "Module layout" and owner answer
// "Layout and search", option A): the layout- and extension-aware request encoder, the YXANALZ
// and ABOUT commands, the ABOUT reply parser, and the `--ext` profile on the Gomocup side (EP-06:
// the library builds the extension commands and guards the parse rules). Pure functions plus one
// stateless ProtocolCommands; safe to call from any thread.
#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>

#include "core/protocol.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/parse/line_parser.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::cli {

/// The RequestEncoder of the CLI. A default layout without extensions is encoded by
/// encode::defaultGomocupRequest; anything else is encode::gomocupSetupLines and then BEGIN, or a
/// BOARD block with the walls as `x,y,3` (walls need a block, even on an empty board).
[[nodiscard]] EncodedRequest encodeGomocupRequest(const SearchRequest& request);

/// Turns Rapfi's ABOUT reply (`name="..", version="..", ...` on one line) into
/// CustomEvent{"about", key/value strings in line order}; anything else is UnparsedEvent.
[[nodiscard]] SearchEvent parseAboutLine(std::string_view line);

/// Returns the engine and console parser: `extra` (extension-file rules, may be empty), then
/// parseAboutLine, then parseGomocupLine.
[[nodiscard]] parse::LineParser gomocupLineParser(parse::LineParser extra = {});

/// Returns the parser of the extension parse rules, for gomocupLineParser(extra):
/// gomocupProfileParser with parseAboutLine as its guard, so no rule claims a move, SWAP or the
/// ABOUT reply that identify() and the stop nudge wait for. Call dropGomocupTerminalShapes first
/// to report the rules that would. Empty parser for a profile without shapes. Error: a shape
/// that does not compile (profile::userShapes). The parser and its copies may run on several
/// reader threads at once.
[[nodiscard]] std::expected<parse::LineParser, std::string> gomocupExtensionParser(
    const profile::Profile& profile);

/// The profile's frames for GomocupEngine (gomocupProfileFrames), with the ABOUT reply guarded
/// like a terminal line, as in gomocupExtensionParser. No kinds for a profile without frames.
/// Error: a frame that does not compile (profile::userFrames).
[[nodiscard]] std::expected<GomocupFrames, std::string> gomocupExtensionFrames(
    const profile::Profile& profile);

/// Gomocup commands for the session. YXANALZ is V2 Rapfi only (AUD-08); V3 answers
/// `ERROR Unknown command: YXANALZ`.
class GomocupProtocol final : public ProtocolCommands {
  public:
    /// Sets up the position with YXBOARD (which does not search), then `YXANALZ`, one `x,y`
    /// line per candidate and DONE, as an Until ending on a terminal event or on a reply
    /// analysisEnd() classifies. V2's per-entry `ERROR ... ignored.` and `ERROR Coord is not valid
    /// or empty.` lines do not end it: the search on the remaining cells follows. The limit INFO
    /// lines bound the engine's own time: a command gets no deadline from DeadlineEngine.
    [[nodiscard]] std::expected<Command, EngineError> analyze(
        const SearchRequest& request, std::span<const Coord> candidates) const override;
    /// NoValidMove for `ERROR No valid analyze move` (V2: nothing survived, no search), Unsupported
    /// for `ERROR Unknown command: YXANALZ` (V3). Only the YXANALZ token counts: V2 answers a
    /// setup line it does not know (INFO WALL) with `ERROR Unknown command: 7,7` and still
    /// searches.
    [[nodiscard]] AnalysisEnd analysisEnd(const SearchEvent& event) const override;
    /// `ABOUT` as an Until ending on its reply, a terminal event or an ERROR reply.
    [[nodiscard]] Command about() const override;
    /// Returns `ABOUT`: one reply line, answered by an idle engine (dropped while thinking).
    [[nodiscard]] std::string_view nudgeLine() const override { return "ABOUT"; }
    /// True for CustomEvent "about".
    [[nodiscard]] bool isNudgeReply(const SearchEvent& event) const override;
    /// True for a MessageEvent starting with `ERROR` (GomocupEngine turns ERROR lines into it).
    [[nodiscard]] bool isErrorReply(const SearchEvent& event) const override;
    /// True when `rules` has a Gomocup rule id (encode::gomocupRuleId).
    [[nodiscard]] bool supports(const Rules& rules) const override;
    /// encode::profileCommand: with `setup=position` the setup lines and a YXBOARD block first
    /// (Rapfi answers position commands with `No game has been started` otherwise), then the head
    /// with its args, the position block lines and the terminator. Errors: Unsupported for a setup
    /// with rules without a Gomocup rule id or arguments that do not fit `def`.
    [[nodiscard]] std::expected<Command, EngineError> extension(
        const profile::CommandDef& def, std::span<const Value> args,
        const SearchRequest& request) const override;
};

}  // namespace gomo::cli
