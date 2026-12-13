#pragma once

#include <expected>
#include <functional>
#include <string>
#include <vector>

#include "gomo/core/coord.hpp"
#include "gomo/core/engine_port.hpp"
#include "gomo/core/limits.hpp"
#include "gomo/core/position.hpp"
#include "gomo/core/rules.hpp"

namespace gomo {

/// Everything one search asks of an engine: the stored rules plus the startSearch arguments.
struct SearchRequest {
    Rules    rules{};   ///< Rules set by setRules (the adapter's default if never set).
    Position position;  ///< Position to search from.
    Limits   limits{};  ///< Limits of this search.
    /// Root moves excluded for this search (full replace per search, ADR-09).
    std::vector<Coord> rootExclusions{};
    /// Principal variations wanted from this search (1 = single PV; capped by maxMultiPv, ADR-13).
    int multiPv{1};
    /// Minimum distance between the first mover's first two stones (0 disables it, ADR-13).
    int minSecondMoveDistance{0};
};

/// The lines of one encoded search request, or why it cannot be sent.
using EncodedRequest = std::expected<std::vector<std::string>, EngineError>;

/// Turns one search request into the protocol lines that start it.
/// Returns every line of one startSearch, in order; an error (normally Unsupported) means
/// nothing is sent. It runs under the adapter lock: it must be pure, must not block and must
/// not call back into the adapter.
using RequestEncoder = std::function<EncodedRequest(const SearchRequest&)>;

}  // namespace gomo
