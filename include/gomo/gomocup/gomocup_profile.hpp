// A profile on the Gomocup side (adapter layer, ADR-05 rule 5, design EP-08): the load-time check
// that drops shapes claiming a terminal line, the guarded parser for the adapter's parser seam
// (GomocupEngine, chained before parseGomocupLine), its frames (EP-09), and the lines of a
// profile command (EP-05).
#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/core/command_port.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/core/value.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/parse/line_parser.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/profile.hpp"
#include "gomo/profile/shapes.hpp"

namespace gomo {

/// Sample Gomocup lines a profile shape may not match: moves, SWAP, ERROR replies and a Rapfi
/// ABOUT reply. Static storage; safe on any thread.
[[nodiscard]] std::span<const std::string_view> gomocupTerminalSamples();

/// Removes from `profile` every shape whose pattern is found in a terminal sample, field types
/// ignored, and returns one error per removed shape, in profile order, with its source:
/// `parse rule '<name>' matches the Gomocup line '<sample>' (a rule may not claim moves, SWAP,
/// ERROR or the ABOUT reply)`. A pattern that does not compile is kept (userShapes reports it).
/// Call it once after loading, before gomocupProfileParser.
[[nodiscard]] std::vector<profile::LoadError> dropGomocupTerminalShapes(profile::Profile& profile);

/// A parser for GomocupEngine's seam, to chain before parseGomocupLine: the profile's shapes in
/// Tier::User behind a Tier::Terminal guard. A line that parseGomocupLine reads as terminal (a
/// move, SWAP), or that `protect` parses to anything but UnparsedEvent (for example an
/// application's ABOUT reply parser), gives UnparsedEvent, so the chained fallback reads it;
/// so does a line no shape matches. Empty parser when the profile has no shapes. Built once and
/// immutable: the parser and its copies may run on several reader threads at once, so
/// `protect` (kept inside) must be safe to call concurrently. Errors: those of
/// profile::userShapes.
[[nodiscard]] std::expected<parse::LineParser, std::string> gomocupProfileParser(
    const profile::Profile& profile, parse::LineParser protect = {});

/// Frames for GomocupEngine's constructor: the profile's frames (profile::userFrames) in profile
/// order, each complete frame mapped by a compiled profile mapper, with terminal tests for the
/// lines parseGomocupLine reads as terminal and every line `protect` parses to anything but
/// UnparsedEvent, so a frame never claims a move or, for example, an application's ABOUT reply. No
/// kinds when the profile has no frames. The tests and the mapper are immutable and safe to run on
/// several reader threads; `protect` must be too. Errors: those of profile::userFrames and
/// profile::compileFrameMapper.
[[nodiscard]] std::expected<GomocupFrames, std::string> gomocupProfileFrames(
    const profile::Profile& profile, parse::LineParser protect = {});

/// Resolves `profile.capabilities` on top of GomocupEngine::defaultCapabilities() (ADR-08).
/// A profile without a `capabilities` line gives GomocupEngine's adapter defaults.
[[nodiscard]] Capabilities gomocupProfileCapabilities(const profile::Profile& profile) noexcept;

/// Compiles `profile.fatalErrors` for GomocupEngine's fatal-error seam (ADR-08).
/// Returns an empty matcher when the profile declares no fatal patterns. Errors: those of
/// profile::fatalErrorMatcher.
[[nodiscard]] std::expected<profile::FatalErrorMatcher, std::string> gomocupProfileFatalErrors(
    const profile::Profile& profile);

/// Builds a RequestEncoder from `profile.request` for GomocupEngine's encoder seam (ADR-09).
/// Returns an empty RequestEncoder when the profile declares no request template (so GomocupEngine
/// uses its built-in encoder). Errors: those of profile::requestEncoder.
[[nodiscard]] std::expected<RequestEncoder, std::string> gomocupProfileRequestEncoder(
    const profile::Profile& profile);

/// Builds the BlockRule for GomocupEngine from `profile.request`: starts with gomocupBlocks()
/// (BOARD, YXBOARD, SWAP2BOARD, YXBLOCK closed by DONE) and adds any extra DONE-terminated block
/// heads declared by `profile.request` (ADR-07, ADR-09).
[[nodiscard]] encode::BlockRule gomocupProfileBlocks(const profile::Profile& profile);

}  // namespace gomo

namespace gomo::encode {

/// Builds the Gomocup lines of profile command `def` called with `args` on `request`'s position:
/// when `def.setupPosition`, gomocupSetupLines and a YXBOARD block (moves and walls; it sets the
/// position without a search); then the head, `def.head` and each argument via format(Value)
/// joined by one space; when `def.blockPosition`, one line per move and wall (as in boardBlock,
/// without its head and DONE); then `def.terminator` if set. All of it is in `lines`.
/// The completion is None: when `def.until` is set the caller sets
/// profile::completion(*def.until, ...) before CommandPort::execute.
/// `args` match `def.args` one to one: Int int64, Double a finite double, Bool bool, Coord a Coord
/// and Coords a non-empty std::vector<Coord>, every cell on the board; String a std::string with no
/// control character (it could start a new line).
/// Errors: Unsupported, nothing built, when `def` fails profile::checkCommandDef, the arguments
/// do not match, or the setup lines are Unsupported.
[[nodiscard]] std::expected<Command, EngineError> profileCommand(const profile::CommandDef& def,
                                                                 std::span<const Value>     args,
                                                                 const SearchRequest& request);

}  // namespace gomo::encode
