#include "core/analysis.hpp"

#include <algorithm>
#include <utility>

namespace gomo::cli {

std::vector<Coord> principalVariation(const InfoEvent& info) {
    if (!info.principalVariation.empty()) return info.principalVariation;
    if (info.candidates.empty()) return {};
    const auto best = std::ranges::find(info.candidates, std::optional<int>{1}, &Candidate::rank);
    return best != info.candidates.end() ? best->principalVariation
                                         : info.candidates.front().principalVariation;
}

std::optional<std::int64_t> nodesPerSecond(
    std::optional<std::int64_t> nodes, std::optional<std::chrono::milliseconds> elapsed) noexcept {
    if (!nodes || !elapsed || elapsed->count() <= 0) return std::nullopt;
    return *nodes * 1000 / elapsed->count();
}

void AnalysisReport::add(const InfoEvent& info) {
    empty_ = false;
    if (info.depth) depth_ = info.depth;
    if (info.nodes) nodes_ = info.nodes;
    if (info.elapsed) elapsed_ = info.elapsed;
    // Both from the same line: nodes and time of different lines would give a made-up speed.
    if (auto speed = nodesPerSecond(info.nodes, info.elapsed)) nps_ = speed;
    if (info.score) score_ = info.score;
    // Rapfi's closing summary line has no PV: keep the last line that had one. A line holding
    // only lower-ranked candidates (Rapfi's `(2)` line) is not the best line.
    const bool lowerOnly = info.principalVariation.empty() && !info.candidates.empty() &&
                           std::ranges::all_of(info.candidates, [](const Candidate& c) {
                               return c.rank && *c.rank > 1;
                           });
    if (auto line = principalVariation(info); !line.empty() && !lowerOnly) {
        bestLine_ = std::move(line);
    }
    for (const Candidate& candidate : info.candidates) {
        const auto same = std::ranges::find_if(rows_, [&candidate](const Candidate& row) {
            if (candidate.rank) return row.rank == candidate.rank;
            return !row.rank && candidate.move && row.move == candidate.move;
        });
        if (same != rows_.end()) {
            *same = candidate;
        } else {
            rows_.push_back(candidate);
        }
    }
    // Ranked rows first by rank; stable keeps unranked rows in arrival order.
    std::ranges::stable_sort(rows_, [](const Candidate& a, const Candidate& b) {
        if (a.rank && b.rank) return *a.rank < *b.rank;
        return a.rank.has_value() && !b.rank.has_value();
    });
}

void AnalysisReport::clear() { *this = AnalysisReport{}; }

}  // namespace gomo::cli
