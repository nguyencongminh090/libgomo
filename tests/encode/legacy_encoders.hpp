// Frozen copy of the encoders and format(Value) before GRAM-09 (test oracle, never edited).
#pragma once

#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/core/search_request.hpp"
#include "gomo/core/value.hpp"

namespace gomo::legacy {

/// Today's gomo::format(Value).
[[nodiscard]] std::string format(const Value& value);

/// Today's encode::boardBlock.
[[nodiscard]] std::vector<std::string> boardBlock(std::string_view             command,
                                                  std::span<const Move>        moves,
                                                  std::span<const std::string> extra = {});

/// Today's encode::defaultGomocupRequest.
[[nodiscard]] EncodedRequest defaultGomocupRequest(const SearchRequest& request);

/// Today's encode::defaultGtpRequest.
[[nodiscard]] EncodedRequest defaultGtpRequest(
    const SearchRequest& request, std::optional<std::chrono::milliseconds> analyzeInterval);

/// Today's encode::defaultKataGomoRequest.
[[nodiscard]] EncodedRequest defaultKataGomoRequest(const SearchRequest& request);

}  // namespace gomo::legacy
