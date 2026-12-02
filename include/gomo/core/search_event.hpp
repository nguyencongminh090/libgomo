#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "gomo/core/coord.hpp"
#include "gomo/core/score.hpp"
#include "gomo/core/side.hpp"
#include "gomo/core/token.hpp"
#include "gomo/core/value.hpp"

namespace gomo {

/// One candidate move reported during a search (e.g. a ranked line or an analysis entry).
struct Candidate {
    std::optional<int>          rank{};      ///< 1 = best; empty when the engine prints no rank.
    std::optional<Coord>        move{};      ///< Candidate move; empty for pass or when not sent.
    std::optional<Score>        score{};     ///< Evaluation of this move.
    std::optional<std::int64_t> visits{};    ///< Visits or nodes spent on this move only.
    std::optional<double>       winrate{};   ///< 0..1, perspective as reported by the engine.
    std::optional<double>       drawrate{};  ///< 0..1; empty when the engine reports none.
    std::vector<Coord>          principalVariation{};  ///< Line from this move, first move first.

    bool operator==(const Candidate&) const = default;
};

/// Progress report during a search. Every field is optional: engines differ in what they print.
/// `nodes` is the search total (per-move visits live on `Candidate::visits`); `score` and
/// `principalVariation` come only from an unranked line or the rank-1 candidate.
struct InfoEvent {
    std::optional<int>                       depth{};    ///< Search depth reached, in plies.
    std::optional<std::int64_t>              nodes{};    ///< Nodes searched so far.
    std::optional<Score>                     score{};    ///< Evaluation of the best line.
    std::optional<std::chrono::milliseconds> elapsed{};  ///< Time since the search started.
    std::vector<Coord> principalVariation{};  ///< Best line, first move first; empty if not sent.
    std::vector<Candidate> candidates{};      ///< Candidate moves in this report; empty if none.
    /// Side to move at search start, stamped by the adapter; empty without a position (ADR-10).
    std::optional<Side> sideToMove{};
    std::optional<int>  pvCount{};  ///< Total PV lines in this iteration, when reported (ADR-10).

    bool operator==(const InfoEvent&) const = default;
};

/// The engine's chosen move. Terminal.
struct BestMoveEvent {
    Coord coord{};  ///< Where the engine plays.

    constexpr bool operator==(const BestMoveEvent&) const = default;
};

/// The engine chose to swap sides in an opening protocol.
struct SwapEvent {
    constexpr bool operator==(const SwapEvent&) const = default;
};

/// The engine passed. Gomoku has no pass; callers may treat this as an error.
struct PassEvent {
    constexpr bool operator==(const PassEvent&) const = default;
};

/// The search failed: the engine reported a fatal error, went away, or did not answer in time.
/// Terminal.
struct ErrorEvent {
    std::string message{};  ///< Human-readable reason; not meant to be parsed.

    bool operator==(const ErrorEvent&) const = default;
};

/// The engine resigned. Terminal; the game is lost for the engine's side, nothing more is implied.
struct ResignEvent {
    constexpr bool operator==(const ResignEvent&) const = default;
};

/// Free text the engine sent on purpose (e.g. Gomocup `MESSAGE <text>` that is not an info shape).
/// Not terminal; the text is kept raw.
struct MessageEvent {
    std::string text{};  ///< The text after a `MESSAGE ` prefix, else the whole line.

    bool operator==(const MessageEvent&) const = default;
};

/// A line the parser did not understand at all. Kept so nothing an engine says is silently lost.
struct UnparsedEvent {
    std::string line{};  ///< The whole line, without the line ending.
    /// Best-effort typed reading of `line`, one guessed token per word (ADR-04 rule 4). Filled by
    /// the shape matcher's fallback; empty from parsers that do not guess.
    std::vector<lex::GuessedToken> tokens{};

    /// Compares `line` only: filled `tokens` are a function of `line`, and parsers that do not
    /// guess leave them empty, so both forms of one line compare equal.
    bool operator==(const UnparsedEvent& other) const { return line == other.line; }
};

/// Output only an application's own parser understands, as typed fields. Not terminal.
struct CustomEvent {
    std::string tag{};  ///< Names the kind of output, chosen by the parser that made it.
    std::vector<std::pair<std::string, Value>> fields{};  ///< Key and value, in line order.

    bool operator==(const CustomEvent&) const = default;
};

/// Everything an EventSink can receive. BestMove, Swap, Pass, Resign and Error end a search;
/// Info, Message, Unparsed and Custom do not.
using SearchEvent = std::variant<InfoEvent, BestMoveEvent, SwapEvent, PassEvent, ResignEvent,
                                 ErrorEvent, MessageEvent, UnparsedEvent, CustomEvent>;

/// Says whether `event` ends a search: Info, Message, Unparsed and Custom do not, every other
/// type does.
/// The one place that decides it, so a new event type cannot be classified differently by each
/// adapter or decorator (ADR-01).
[[nodiscard]] constexpr bool isTerminal(const SearchEvent& event) noexcept {
    return !std::holds_alternative<InfoEvent>(event) &&
           !std::holds_alternative<MessageEvent>(event) &&
           !std::holds_alternative<UnparsedEvent>(event) &&
           !std::holds_alternative<CustomEvent>(event);
}

}  // namespace gomo
