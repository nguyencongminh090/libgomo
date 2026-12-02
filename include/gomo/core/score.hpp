// Score shared by search events and the token layer (core).
#pragma once

#include <limits>
#include <optional>

#include "gomo/core/side.hpp"

namespace gomo {

/// An engine's evaluation of the position, from the side to move's point of view.
struct Score {
    /// What `value` measures.
    enum class Kind {
        Eval,         ///< A heuristic evaluation; higher is better for the side to move.
        MateIn,       ///< The side to move wins in `value` moves.
        MatedIn,      ///< The side to move loses in `value` moves.
        MateUnknown,  ///< The side to move wins in an unknown number of moves (`value` unused).
        MatedUnknown  ///< The side to move loses in an unknown number of moves (`value` unused).
    };

    Kind kind{Kind::Eval};  ///< How to read `value`.
    /// Engine units for Eval; moves for MateIn / MatedIn; unused for MateUnknown / MatedUnknown.
    int value{};

    constexpr bool operator==(const Score&) const = default;
};

/// Whose point of view an engine's reported win rate uses (ADR-10).
enum class WinratePerspective {
    SideToMove,  ///< The side to move at the root of the search.
    Black,       ///< Always Black's win rate.
    White,       ///< Always White's win rate.
    Unknown      ///< Not declared or unverified; cannot be converted safely.
};

/// Returns `score` (side-to-move view) from Black's point of view: unchanged when `side` is Black,
/// negated when White (`Eval` flips sign, clamping `INT_MIN` to `INT_MAX`; `MateIn`/`MatedIn`
/// and `MateUnknown`/`MatedUnknown` swap).
[[nodiscard]] constexpr Score blackView(Score score, Side side) noexcept {
    if (side == Side::Black) return score;
    switch (score.kind) {
    case Score::Kind::Eval:
        return Score{Score::Kind::Eval, score.value == std::numeric_limits<int>::min()
                                            ? std::numeric_limits<int>::max()
                                            : -score.value};
    case Score::Kind::MateIn: return Score{Score::Kind::MatedIn, score.value};
    case Score::Kind::MatedIn: return Score{Score::Kind::MateIn, score.value};
    case Score::Kind::MateUnknown: return Score{Score::Kind::MatedUnknown, 0};
    case Score::Kind::MatedUnknown: return Score{Score::Kind::MateUnknown, 0};
    }
    return score;
}

/// Returns `winrate` (0..1) from Black's point of view under `perspective` and `side` (the side to
/// move at search start): unchanged for `Black`, `1.0 - winrate` for `White`, flipped only when
/// `side` is White for `SideToMove`, and empty for `Unknown` or when `SideToMove` has no `side`.
[[nodiscard]] constexpr std::optional<double> blackView(
    double winrate, std::optional<Side> side,
    WinratePerspective perspective = WinratePerspective::SideToMove) noexcept {
    switch (perspective) {
    case WinratePerspective::Black: return winrate;
    case WinratePerspective::White: return 1.0 - winrate;
    case WinratePerspective::SideToMove:
        if (!side) return std::nullopt;
        return *side == Side::Black ? winrate : 1.0 - winrate;
    case WinratePerspective::Unknown: return std::nullopt;
    }
    return std::nullopt;
}

}  // namespace gomo
