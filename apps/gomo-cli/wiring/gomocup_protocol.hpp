// Gomocup wiring for gomo-cli (wiring layer, planning gomo-cli "Module layout" and owner answer
// "Layout and search", option A): the layout- and extension-aware request encoder, the YXANALZ
// and ABOUT commands, the ABOUT reply parser, and the `--ext` definitions (CLI-09: extension
// commands, the regex parse rules and their load check). Pure functions plus one stateless
// ProtocolCommands; safe to call from any thread except checkGomocupParseRules (UI thread).
#pragma once

#include <span>
#include <string_view>
#include <vector>

#include "core/protocol.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/parse/line_parser.hpp"

namespace gomo::cli {

/// Returns the lines before the position: START n (RECTSTART w,h), INFO rule, INFO max_moves,
/// the limit INFO lines, then `INFO <key> <value>` per rule and layout extension (format(Value)),
/// then `INFO WALL x,y` per blocked cell, `INFO TORUS 1` and `INFO YXPORTAL a b`. Errors:
/// Unsupported for rules without a Gomocup rule id.
[[nodiscard]] EncodedRequest gomocupSetupLines(const SearchRequest& request);

/// The RequestEncoder of the CLI. A default layout without extensions is encoded by
/// encode::defaultGomocupRequest; anything else is gomocupSetupLines and then BEGIN, or a BOARD
/// block with the walls as `x,y,3` (walls need a block, even on an empty board).
[[nodiscard]] EncodedRequest encodeGomocupRequest(const SearchRequest& request);

/// Turns Rapfi's ABOUT reply (`name="..", version="..", ...` on one line) into
/// CustomEvent{"about", key/value strings in line order}; anything else is UnparsedEvent.
[[nodiscard]] SearchEvent parseAboutLine(std::string_view line);

/// Returns the engine and console parser: `extra` (extension-file rules, may be empty), then
/// parseAboutLine, then parseGomocupLine.
[[nodiscard]] parse::LineParser gomocupLineParser(parse::LineParser extra = {});

/// Returns the sample Gomocup lines a parse rule must not match: gomo::gomocupTerminalSamples(),
/// so the load check, the tier-1 test and the library check share one list (EP-04).
[[nodiscard]] std::span<const std::string_view> gomocupTerminalSamples();

/// Removes from `rules` each parse rule whose regex matches a sample Gomocup line the adapter
/// relies on (a move `7,7`, `SWAP`, an `ERROR` line, the ABOUT reply) and returns one `file:line`
/// error each. Run time is guarded separately: tier 1 of extensionLineParser keeps such lines
/// from every rule (ADR-04 rule 3). UI thread, at load.
[[nodiscard]] std::vector<ExtError> checkGomocupParseRules(std::vector<ExtParseRule>& rules);

/// Returns the LineParser of the extension parse rules, for gomocupLineParser(extra). The rules
/// are tier-2 shapes of one ShapeSet, tried in file order: the first whose regex is found in the
/// line (std::regex_search; anchor with `^`/`$`) and whose captures fit their field types gives
/// CustomEvent{tag, fields}. Tier 1 holds the lines parseGomocupLine finds terminal and the ABOUT
/// reply, so no rule claims them: they, and lines no rule matches, give UnparsedEvent. The set is
/// shared read-only, so copies of the parser may run on any reader thread at once. Empty `rules`
/// give an empty parser.
[[nodiscard]] parse::LineParser extensionLineParser(std::vector<ExtParseRule> rules);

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
    /// `setup=position`: gomocupSetupLines and a YXBOARD block first (Rapfi answers position
    /// commands with `No game has been started` otherwise). Then the head with its args
    /// (format(Value)), with `block=position` one `x,y,c` line per move and `x,y,3` per wall, and
    /// the terminator. Errors: Unsupported for a setup with rules without a Gomocup rule id.
    [[nodiscard]] std::expected<Command, EngineError> extension(
        const ExtCommandDef& def, std::span<const Value> args,
        const SearchRequest& request) const override;
};

}  // namespace gomo::cli
