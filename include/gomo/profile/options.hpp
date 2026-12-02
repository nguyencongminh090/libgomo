#pragma once

#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/core/option_schema.hpp"

namespace gomo::profile {

/// A typed option and the single protocol line that sets it (ADR-08).
struct OptionDef {
    OptionSchema schema{};  ///< Name, value type, bounds and default.
    std::string  setter{};  ///< Line template with exactly one `{value}` placeholder.
};

/// A field of Limits that a profile can map to an engine option.
enum class LimitField {
    TurnTime,   ///< Per-move time in milliseconds.
    MatchTime,  ///< Whole-game time in milliseconds.
    MaxDepth,   ///< Search depth in plies.
    MaxNodes,   ///< Number of search nodes.
};

/// A profile's named engine options and search limit mappings.
struct OptionTable {
    std::vector<OptionDef> definitions{};  ///< In load order.
    /// Maps each configured limit to an integer option by name.
    std::map<LimitField, std::string> limitOptions{};

    /// Returns the definition with this name, or nullptr if the profile omits it.
    [[nodiscard]] const OptionDef* find(std::string_view name) const;
};

/// Checks the schema, default and single-line setter template.
[[nodiscard]] std::expected<void, std::string> checkOptionDef(const OptionDef& def);

/// Formats a setter line after validating the definition and the exact type and range of `value`.
[[nodiscard]] std::expected<std::string, std::string> optionLine(const OptionDef& def,
                                                                 const Value&     value);

}  // namespace gomo::profile
