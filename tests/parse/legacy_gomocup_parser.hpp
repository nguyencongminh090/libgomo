#pragma once

// Frozen copy of parseGomocupLine before GRAM-06, test oracle only.
#include <string_view>

#include "gomo/core/search_event.hpp"

namespace gomo::legacy06 {

SearchEvent parseGomocupLine(std::string_view line);

}  // namespace gomo::legacy06
