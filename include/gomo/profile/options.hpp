#pragma once

#include <expected>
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

/// A profile's named engine options.
struct OptionTable {
    std::vector<OptionDef> definitions{};  ///< In load order.

    /// Returns the definition with this name, or nullptr if the profile omits it.
    [[nodiscard]] const OptionDef* find(std::string_view name) const;
};

/// Checks the schema, default and single-line setter template.
[[nodiscard]] std::expected<void, std::string> checkOptionDef(const OptionDef& def);

/// Formats a setter line after validating the definition and the exact type and range of `value`.
[[nodiscard]] std::expected<std::string, std::string> optionLine(const OptionDef& def,
                                                                 const Value&     value);

}  // namespace gomo::profile
