// Search request template model (profile layer, ADR-09): ordered conditional steps, rule table
// and block shapes that turn a SearchRequest into wire lines without protocol-specific C++ code.
#pragma once

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "gomo/core/rules.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/profile/options.hpp"

namespace gomo::profile {

struct CapabilitiesPatch;
struct Profile;

/// Maps one (BoardRule, OpeningRule, Rules::extensions) combination to its engine wire text.
struct RuleMapping {
    BoardRule                          board{BoardRule::Freestyle};     ///< Win condition.
    OpeningRule                        opening{OpeningRule::FreeOpen};  ///< Opening protocol.
    std::map<std::string, std::string> extensions{};  ///< Required exact Rules::extensions pairs.
    std::string                        value{};       ///< Text substituted for `{rule}`.

    /// Compares every field.
    bool operator==(const RuleMapping&) const = default;
};

/// Condition gating whether a request step emits lines for one SearchRequest (ADR-09).
enum class RequestCondition {
    Always,             ///< Always runs.
    Square,             ///< Runs when position.width() == position.height().
    Rect,               ///< Runs when position.width() != position.height().
    MaxMoves,           ///< Runs when rules.maxMoves is set.
    Torus,              ///< Runs when layout.torus is true.
    EmptyBoard,         ///< Runs when both moves and blocked cells are empty.
    HasBoardEntries,    ///< Runs when either moves or blocked cells are non-empty.
    NoMoves,            ///< Runs when position.moves() is empty.
    HasMoves,           ///< Runs when position.moves() is non-empty.
    HasWalls,           ///< Runs when layout.blocked is non-empty.
    HasPortals,         ///< Runs when layout.portals is non-empty.
    HasRootExclusions,  ///< Runs when request.rootExclusions is non-empty.
    NoRootExclusions,   ///< Runs when request.rootExclusions is empty.
    MultiPv,            ///< Runs for multiple PVs without a distance override (ADR-13).
    SecondMoveBlack,    ///< Runs for a positive distance with two stones and Black to move.
    SecondMoveWhite,    ///< Runs for a positive distance with one stone and White to move.
    ExplicitSearch,     ///< Runs for multiple PVs or an applicable distance constraint.
};

/// Collection iterated by a ForEachStep or collection BlockStep (ADR-09).
enum class RequestLoop {
    Wall,           ///< Blocked cells in BoardLayout::blocked (`{coord}`, `{x}`, `{y}`).
    Portal,         ///< Linked pairs in BoardLayout::portals (`{a}`, `{b}`, `{ax}`..`{by}`).
    RootExclusion,  ///< Cells in SearchRequest::rootExclusions (`{coord}`, `{x}`, `{y}`).
};

/// Emits one formatted line when `condition` holds and `unless` does not.
struct LineStep {
    RequestCondition                condition{RequestCondition::Always};  ///< Gate condition.
    std::string                     line{};    ///< Line template with placeholders.
    std::optional<RequestCondition> unless{};  ///< Skips the entire step when true.

    /// Compares every field.
    bool operator==(const LineStep&) const = default;
};

/// Emits one formatted line per item in `each` when `condition` holds and `unless` does not.
struct ForEachStep {
    RequestCondition                condition{RequestCondition::Always};  ///< Gate condition.
    RequestLoop                     each{RequestLoop::Wall};  ///< Collection to iterate.
    std::string                     line{};                   ///< Line template per item.
    std::optional<RequestCondition> unless{};                 ///< Skips the entire step when true.

    /// Compares every field.
    bool operator==(const ForEachStep&) const = default;
};

/// Emits mapped search limit lines from Profile::options in Limits field order (ADR-08, ADR-09).
struct LimitsStep {
    RequestCondition condition{RequestCondition::Always};  ///< Gate condition.

    /// Compares the gate condition.
    bool operator==(const LimitsStep&) const = default;
};

/// Emits a head line, body entries (board moves + optional walls, or one collection), and a
/// terminator line when `condition` holds and `unless` does not (ADR-07, ADR-09).
struct BlockStep {
    RequestCondition           condition{RequestCondition::Always};  ///< Gate condition.
    std::string                head{};                               ///< Opening line (e.g. BOARD).
    std::string                terminator{};                         ///< Closing line (e.g. DONE).
    std::optional<std::string> moveLine{};     ///< Board block move entry (e.g. `{coord},{stone}`).
    std::optional<std::string> wallLine{};     ///< Board block wall entry (e.g. `{coord},3`).
    std::optional<RequestLoop> each{};         ///< Collection block source (mutually exclusive).
    std::string                entryLine{};    ///< Collection block entry template.
    std::optional<RequestCondition> unless{};  ///< Skips the entire step when true.

    /// Compares every field.
    bool operator==(const BlockStep&) const = default;
};

/// One ordered step in a profile's search request script.
using RequestStep = std::variant<LineStep, ForEachStep, LimitsStep, BlockStep>;

/// Declarative search request script and rule lookup table held by a Profile (ADR-09).
struct RequestTemplate {
    std::vector<RuleMapping> rules{};  ///< Rule mappings in load order.
    std::vector<RequestStep> steps{};  ///< Script steps in load order.

    /// True when neither rule mappings nor steps have been declared.
    [[nodiscard]] bool empty() const noexcept { return rules.empty() && steps.empty(); }

    /// True if any step iterates or emits SearchRequest::rootExclusions.
    [[nodiscard]] bool handlesRootExclusions() const noexcept;

    /// Finds the exact RuleMapping for `target`, or nullptr if none matches.
    [[nodiscard]] const RuleMapping* findRule(const Rules& target) const;

    /// Compares rules and steps.
    bool operator==(const RequestTemplate&) const = default;
};

/// Checks one RuleMapping on its own: non-empty wire value, non-empty extension keys/values, and
/// no control characters. The error is one line.
[[nodiscard]] std::expected<void, std::string> checkRuleMapping(const RuleMapping& mapping);

/// Checks one RequestStep on its own: valid templates, allowed placeholders for its kind and
/// condition, non-empty head/terminator, and no control characters. The error is one line.
[[nodiscard]] std::expected<void, std::string> checkRequestStep(const RequestStep& step);

/// Checks the full RequestTemplate: valid mappings without duplicate rule keys, valid steps, and
/// at least one rule mapping when any step uses `{rule}`. The error is one line.
[[nodiscard]] std::expected<void, std::string> checkRequestTemplate(const RequestTemplate& tmpl);

/// Encodes `request` using `profile.request`, `profile.options` and `profile.capabilities`.
/// Pure and safe to call on any thread. Returns EngineError::Unsupported when the template cannot
/// express any part of `request` (unmapped rules, invalid limits, off-board exclusions, unhandled
/// layout or rectangular board).
[[nodiscard]] EncodedRequest encodeRequest(const Profile& profile, const SearchRequest& request);

/// Builds a pure RequestEncoder closure from `profile.request`. Returns an empty RequestEncoder
/// when `profile.request` is empty, or an error string when checkRequestTemplate fails.
[[nodiscard]] std::expected<RequestEncoder, std::string> requestEncoder(const Profile& profile);

}  // namespace gomo::profile
