// A profile's shapes on the Gomocup parse side (adapter layer, ADR-05 rule 5, design EP-08): the
// load-time check that drops shapes claiming a terminal line, and the guarded parser for the
// adapter's parser seam (GomocupEngine, chained before parseGomocupLine).
#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/parse/line_parser.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/profile.hpp"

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

}  // namespace gomo
