// The engine console's history, filters and pause (app core layer, planning gomo-cli F3). Fed with
// the queue items the session drained, on the UI thread; makeView() gives the panel its rows.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

#include "core/event_queue.hpp"
#include "core/view_models.hpp"

namespace gomo::cli {

/// Bounded console history with per-kind filters and a pause that freezes the view while new rows
/// are still kept. UI thread only.
class ConsoleLog {
  public:
    /// The planning's bound (gomo-cli "Risks": a ring of 10 000 lines).
    static constexpr std::size_t kDefaultCapacity = 10'000;

    /// Keeps at most `capacity` rows (at least 1), dropping the oldest first. Every kind is shown.
    explicit ConsoleLog(std::size_t capacity = kDefaultCapacity);

    /// Adds the rows of one drained item: a raw line as `>>`/`<<` rows, a Closed item as a `--`
    /// row with its reason and exit status. Engine events add nothing (their line is already in).
    void append(const QueueItem& item);
    /// Adds `text` after `prefix` as rows of `kind`. A line break in the text (a refused write may
    /// hold one) starts a new row with the same prefix; other control characters are escaped.
    void add(ConsoleKind kind, std::string_view prefix, std::string_view text);

    /// Shows or hides the rows of `kind`.
    void toggle(ConsoleKind kind) noexcept;
    /// True when rows of `kind` are shown.
    [[nodiscard]] bool shown(ConsoleKind kind) const noexcept;

    /// Freezes the view at the newest row, or goes back to following new rows (scrolling ends).
    void setPaused(bool paused) noexcept;
    /// True while the view is frozen.
    [[nodiscard]] bool paused() const noexcept { return paused_; }
    /// Moves the view `rows` shown rows back (positive) or forward, clamped to the history;
    /// scrolling back pauses first.
    void scroll(int rows);

    /// Rows kept, of every kind.
    [[nodiscard]] std::size_t size() const noexcept { return rows_.size(); }
    /// Rows ever added, including those dropped by the bound.
    [[nodiscard]] std::uint64_t total() const noexcept { return next_; }

    /// Builds the panel's view: at most `maxRows` shown rows ending at the live end, or at the
    /// frozen or scrolled row while paused.
    [[nodiscard]] ConsoleView makeView(std::size_t maxRows) const;

  private:
    struct Entry {
        std::uint64_t seq{};  // position in the whole history, never reused
        ConsoleRow    row{};
    };

    // Shown rows at or before the frozen end, i.e. what scrolling can move over.
    [[nodiscard]] std::size_t visibleCount() const noexcept;

    std::size_t                     capacity_;
    std::deque<Entry>               rows_;
    std::uint64_t                   next_{0};
    std::array<bool, kConsoleKinds> shown_{};
    bool                            paused_{false};
    std::uint64_t                   frozenEnd_{0};  // rows with seq below it are in the view
    std::size_t                     scroll_{0};     // shown rows hidden below the view
};

}  // namespace gomo::cli
