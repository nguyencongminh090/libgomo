// Frozen copy of gomo-cli's Gomocup extension wiring before EP-06 (test oracle, never edited):
// the setup lines, the extension command lines (GomocupProtocol::extension as a free function),
// the parse-rule load check and the regex rule parser. gomo-cli now uses encode::gomocupSetupLines,
// encode::profileCommand, dropGomocupTerminalShapes and gomocupProfileParser instead.
#pragma once

#include <expected>
#include <span>
#include <string_view>
#include <vector>

#include "extension_file.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/core/search_request.hpp"
#include "gomo/parse/line_parser.hpp"

namespace gomo::cli::legacy_ext {

/// The old gomocupSetupLines: START or RECTSTART, INFO rule and limits, extension keys, walls,
/// torus and portals. Unsupported without a Gomocup rule id.
[[nodiscard]] EncodedRequest gomocupSetupLines(const SearchRequest& request);

/// The old GomocupProtocol::extension: setup and YXBOARD, head and args, block, terminator.
[[nodiscard]] std::expected<Command, EngineError> gomocupExtension(const ExtCommandDef&   def,
                                                                   std::span<const Value> args,
                                                                   const SearchRequest&   request);

/// The old gomocupTerminalSamples: the library's list.
[[nodiscard]] std::span<const std::string_view> gomocupTerminalSamples();

/// The old checkGomocupParseRules: drops rules matching a terminal sample, one error each.
[[nodiscard]] std::vector<ExtError> checkGomocupParseRules(std::vector<ExtParseRule>& rules);

/// The old extensionLineParser: the regex rules in Tier::User behind the terminal and ABOUT guard.
[[nodiscard]] parse::LineParser extensionLineParser(std::vector<ExtParseRule> rules);

}  // namespace gomo::cli::legacy_ext
