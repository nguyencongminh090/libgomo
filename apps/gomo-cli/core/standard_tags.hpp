// The standard profile tags gomo-cli renders without knowing the engine (app core layer, ADR-05
// rule 2, EP-10): `gomo.cell` notes on the board, `gomo.status` fields and `gomo.progress`.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gomo/core/search_event.hpp"
#include "gomo/core/value.hpp"

namespace gomo::cli {

/// One `gomo.cell` note: a label (and value) an engine put on a cell.
struct CellNote {
    Coord                coord{};  ///< The cell.
    std::string          label{};  ///< Raw engine text; may be empty.
    std::optional<Value> value{};  ///< Raw; empty when the engine sent none.

    /// Compares every field.
    bool operator==(const CellNote&) const = default;
};

/// One `gomo.status` field.
struct StatusField {
    std::string key{};    ///< Raw engine text.
    Value       value{};  ///< Raw.

    /// Compares both fields.
    bool operator==(const StatusField&) const = default;
};

/// The latest `gomo.progress` report.
struct Progress {
    std::int64_t                done{};   ///< Units done.
    std::optional<std::int64_t> total{};  ///< Units in all; empty when unknown.
    std::string                 text{};   ///< Raw engine text; may be empty.

    /// Compares every field.
    bool operator==(const Progress&) const = default;
};

/// The standard-tag reports of one request: the latest note per cell and field per key, each in
/// first-seen order (rows do not jump), and the latest progress.
struct StandardReports {
    std::vector<CellNote>    cells{};     ///< One per cell.
    std::vector<StatusField> status{};    ///< One per key.
    std::optional<Progress>  progress{};  ///< The latest one.

    /// Keeps `event` when its tag is a standard one and returns true. Any other `gomo.` tag
    /// (reserved) and a standard event missing a required field are claimed too (true, nothing
    /// kept), so they never show as raw custom rows; false for every other tag.
    bool add(const CustomEvent& event);
    /// Forgets every report.
    void clear();
    /// True when nothing is kept.
    [[nodiscard]] bool empty() const noexcept;
};

}  // namespace gomo::cli
