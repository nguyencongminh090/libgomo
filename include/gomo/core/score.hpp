// Score shared by search events and the token layer (core).
#pragma once

namespace gomo {

/// An engine's evaluation of the position, from the side to move's point of view.
struct Score {
    /// What `value` measures.
    enum class Kind {
        Eval,    ///< A heuristic evaluation; higher is better for the side to move.
        MateIn,  ///< The side to move wins in `value` moves.
        MatedIn  ///< The side to move loses in `value` moves.
    };

    Kind kind{Kind::Eval};  ///< How to read `value`.
    int  value{};           ///< Engine units for Eval; number of moves for MateIn / MatedIn.

    constexpr bool operator==(const Score&) const = default;
};

}  // namespace gomo
