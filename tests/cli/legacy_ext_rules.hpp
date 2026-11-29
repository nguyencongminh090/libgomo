// Frozen copy of the gomo-cli parse-rule code before GRAM-08 (test oracle, never edited).
#pragma once

#include "gomo/parse/line_parser.hpp"
#include "legacy/extension_file.hpp"

namespace gomo::cli::legacy {

// EP-06: the extension types now live in the frozen pre-EP-06 copy.
using namespace gomo::cli::legacy_ext;

/// Today's fieldValue: toInt, toDouble, toBool and parseCoordSpec (Xy form only).
[[nodiscard]] std::optional<Value> fieldValue(ExtType type, std::string_view text);

/// Today's extensionLineParser: kProtectedLines-era isProtected, then the regex rules in order.
[[nodiscard]] parse::LineParser extensionLineParser(std::vector<ExtParseRule> rules);

}  // namespace gomo::cli::legacy
