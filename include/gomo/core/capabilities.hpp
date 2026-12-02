// Engine capabilities and stop outcome (core layer, ADR-08): plain value types read before a
// search so callers know whether an engine can interrupt, blocks the host or supports features.
#pragma once

namespace gomo {

/// Declared abilities and execution characteristics of an engine (ADR-08).
/// Default-constructed values represent an unknown or minimal engine (all false or 0).
struct Capabilities {
    bool canStop{false};              ///< True if the engine can interrupt a running search.
    bool blocksHost{false};           ///< True if a search blocks the calling host until done.
    bool enforceableDeadline{false};  ///< True if a search deadline can be enforced.
    bool rectangularBoards{false};    ///< True if non-square boards (width != height) work.
    int  maxMultiPv{0};               ///< Maximum PV lines supported; 0 if unknown or single.
    bool analysisCommand{false};      ///< True if the engine provides an analysis command.

    /// Compares every capability field.
    bool operator==(const Capabilities&) const = default;
};

/// Outcome of EnginePort::requestStop() (ADR-08).
enum class StopResult {
    Sent,         ///< A stop request was issued to the engine.
    Unsupported,  ///< The engine cannot interrupt a running search (canStop is false).
};

}  // namespace gomo
