// Frozen copy of the GTP parsers before GRAM-07, test oracle only.
#pragma once

#include <optional>
#include <string_view>

#include "gomo/parse/gtp_parser.hpp"

namespace gomo::legacy07 {

std::optional<parse::GtpResponseHeader> parseGtpResponseHeader(std::string_view line);
std::optional<parse::GtpVertex> parseGtpVertex(std::string_view text, int width, int height);
SearchEvent                     parseGtpAnalyzeLine(std::string_view line, int width, int height);

}  // namespace gomo::legacy07
