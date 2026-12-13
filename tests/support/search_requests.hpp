// Test support: builds a SearchRequest by moving its parts in (BUILD-01).
// `SearchRequest{rules, *position, limits}` copies the Position after the Rules map is built, and
// g++ 15 at -O2/-O3 reports the map in that copy's exception cleanup as maybe-uninitialized (a
// false positive). Moving the parts in has no throwing step, so the Release build stays clean.
#pragma once

#include <utility>

#include "gomo/core/search_request.hpp"

namespace gomo::test {

// Same field order as SearchRequest; takes each part by value and moves it in.
inline SearchRequest makeRequest(Rules rules, Position position, Limits limits = {},
                                 std::vector<Coord> rootExclusions = {}, int multiPv = 1) {
    return SearchRequest{std::move(rules), std::move(position), limits, std::move(rootExclusions),
                         multiPv};
}

}  // namespace gomo::test
