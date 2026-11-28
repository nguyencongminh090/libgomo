// The analysis data of one request (app core layer, planning gomo-cli F2): the progress reports
// of a `go` or `analyze` merged into one summary and one multi-PV table. UI thread only; the
// session feeds it from drained queue items.
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "gomo/core/coord.hpp"
#include "gomo/core/search_event.hpp"

namespace gomo::cli {

/// Returns the best line of `info`: its own principal variation, else the PV of the rank-1
/// candidate (the first candidate when none is ranked); empty when the report has none.
[[nodiscard]] std::vector<Coord> principalVariation(const InfoEvent& info);

/// Returns nodes per second from one report's `nodes` and `elapsed`; empty when either is
/// missing or elapsed is 0 ms (Rapfi prints `Time 0ms` on its first lines).
[[nodiscard]] std::optional<std::int64_t> nodesPerSecond(
    std::optional<std::int64_t> nodes, std::optional<std::chrono::milliseconds> elapsed) noexcept;

/// The progress reports of one request, merged. Engines spread a report over several lines
/// (Rapfi prints one line per PV and the node count only in its closing summary), so every
/// field keeps its last reported value instead of being wiped by a line that lacks it.
class AnalysisReport {
  public:
    /// Merges one report: each present summary field replaces the kept one; each candidate
    /// replaces the row of the same rank (an unranked one the row of the same move), else it
    /// is added. nps is taken only from a report that holds both nodes and elapsed time.
    void add(const InfoEvent& info);
    /// Forgets everything (a new request starts).
    void clear();

    /// True when no report has been added since the last clear().
    [[nodiscard]] bool empty() const noexcept { return empty_; }
    /// Last reported search depth, in plies.
    [[nodiscard]] std::optional<int> depth() const noexcept { return depth_; }
    /// Last reported total node count.
    [[nodiscard]] std::optional<std::int64_t> nodes() const noexcept { return nodes_; }
    /// Last reported time since the search started.
    [[nodiscard]] std::optional<std::chrono::milliseconds> elapsed() const noexcept {
        return elapsed_;
    }
    /// Nodes per second of the last report that had nodes and a non-zero elapsed time.
    [[nodiscard]] std::optional<std::int64_t> nps() const noexcept { return nps_; }
    /// Last reported score of the best line.
    [[nodiscard]] const std::optional<Score>& score() const noexcept { return score_; }
    /// Last non-empty best line: principalVariation() of a report, skipping reports that hold
    /// only candidates ranked below 1.
    [[nodiscard]] const std::vector<Coord>& bestLine() const noexcept { return bestLine_; }
    /// The multi-PV table: ranked rows by rank, then unranked rows in arrival order.
    [[nodiscard]] const std::vector<Candidate>& candidates() const noexcept { return rows_; }

  private:
    bool                                     empty_{true};
    std::optional<int>                       depth_;
    std::optional<std::int64_t>              nodes_;
    std::optional<std::chrono::milliseconds> elapsed_;
    std::optional<std::int64_t>              nps_;
    std::optional<Score>                     score_;
    std::vector<Coord>                       bestLine_;
    std::vector<Candidate>                   rows_;
};

}  // namespace gomo::cli
