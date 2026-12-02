// Engine identification data (core layer, ADR-08): parsed from an engine's identification reply.
#pragma once

#include <string>

namespace gomo {

/// Identity reported by an engine in response to its identification command (ADR-08).
struct EngineInfo {
    std::string name{};     ///< Engine name (e.g. "Rapfi").
    std::string version{};  ///< Engine version string (e.g. "0.44.01").
    std::string author{};   ///< Engine author or team (e.g. "Rapfi developers").

    /// Compares name, version and author.
    bool operator==(const EngineInfo&) const = default;
};

}  // namespace gomo
