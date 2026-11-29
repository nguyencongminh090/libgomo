// Frozen copy of the gomo-cli parse-rule code before GRAM-08 (test oracle, never edited).
#pragma once

#include "core/extension_file.hpp"
#include "gomo/parse/line_parser.hpp"

namespace gomo::cli::legacy {

/// Today's fieldValue: toInt, toDouble, toBool and parseCoordSpec (Xy form only).
[[nodiscard]] std::optional<Value> fieldValue(ExtType type, std::string_view text);

/// Today's extensionLineParser: kProtectedLines-era isProtected, then the regex rules in order.
[[nodiscard]] parse::LineParser extensionLineParser(std::vector<ExtParseRule> rules);

}  // namespace gomo::cli::legacy
