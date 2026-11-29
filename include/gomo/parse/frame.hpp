// Framing (parse layer, ADR-04 rule 5): engine-sent blocks of lines described as data (open,
// body and close tests) and a per-engine Framer that assembles them one line at a time.
#pragma once

#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/core/line_shape.hpp"

namespace gomo::parse {

/// Says whether one line plays a role in a frame. Runs on the reader thread for every line the
/// framer tests, so it must be fast and must not block.
using LineTest = std::function<bool(std::string_view)>;

/// A named line test: one open, body, close or terminal test of a framer.
struct FrameLine {
    std::string name{};  ///< Names the test in errors; never empty once accepted by a Framer.
    LineTest    test{};  ///< The predicate; never empty once accepted by a Framer.
};

/// A frame line tested by code, for lines no shape describes (for example the GTP blank line).
[[nodiscard]] FrameLine codeLine(std::string name, LineTest test);

/// A frame line that accepts a line when grammar::matchShape(shape, line) matches; the shape's
/// mapper is never run and may be empty. Fails for a custom shape (matchShape never matches it:
/// use codeLine) and with checkShape's reason for any other malformed shape.
[[nodiscard]] std::expected<FrameLine, std::string> shapeLine(grammar::LineShape shape);

/// One kind of engine-sent block: an open line, body lines, a close line. Frames do not nest:
/// while a frame is open only its close and body tests (and the terminals) are tried.
struct FrameKind {
    std::string            name{};   ///< Unique among the kinds of one Framer.
    FrameLine              open{};   ///< A line that starts a frame of this kind.
    std::vector<FrameLine> body{};   ///< A line inside the frame any of these accepts is body.
    FrameLine              close{};  ///< A line that ends the frame; tried before the body.
};

/// One block assembled by a Framer. Owns its text, so it outlives the fed lines.
struct Frame {
    std::size_t                kind{};   ///< 0-based index of its kind in the Framer.
    std::string                open{};   ///< The open line, unchanged.
    std::vector<std::string>   body{};   ///< Body lines in arrival order, unchanged.
    std::optional<std::string> close{};  ///< The close line; empty when the frame was aborted.

    /// True when the frame ended with its close line, false when it was aborted.
    [[nodiscard]] bool complete() const noexcept { return close.has_value(); }

    /// Compares every field.
    bool operator==(const Frame&) const = default;
};

/// What a fed line was.
enum class FrameRole {
    Outside,  ///< Not part of a frame: the caller parses it as a single line.
    Open,     ///< Started a frame.
    Body,     ///< Appended to the open frame.
    Close     ///< Ended the open frame, which is in FrameStep::ended.
};

/// The answer of Framer::feed for one line.
struct FrameStep {
    FrameRole role{FrameRole::Outside};  ///< What the line was.
    /// The frame that ended at this line: complete for Close, aborted (no close) when a terminal
    /// line interrupted it (role Outside). Empty otherwise.
    std::optional<Frame> ended{};

    /// Compares role and frame.
    bool operator==(const FrameStep&) const = default;
};

/// Assembles engine-sent blocks one line at a time. Holds the frame kinds, the terminal tests
/// and at most one open frame. One Framer per engine, owned by the adapter and fed on its reader
/// thread. Not thread-safe and takes no lock: calls must be serialised, as a transport's
/// listener calls are. Never blocks, but runs the tests, which may be caller code, so feed it
/// outside any adapter lock. Copying copies the kinds and the open frame.
class Framer {
  public:
    /// Appends `kind` after the kinds already there; among kinds whose open test accepts a line,
    /// the first added wins. Fails, leaving the framer unchanged, when the kind's name is empty
    /// or already used, or any of its lines has an empty name or an empty test.
    [[nodiscard]] std::expected<void, std::string> add(FrameKind kind);

    /// Adds a terminal test: a line it accepts ends a search, so it is never an open, body or
    /// close line, and it aborts the open frame (ADR-04 rule 3, tier 1). Fails, leaving the
    /// framer unchanged, when `line` has an empty name or an empty test.
    [[nodiscard]] std::expected<void, std::string> addTerminal(FrameLine line);

    /// Classifies `line` and updates the open frame. With no frame open: Open when a kind's open
    /// test accepts it and no terminal does, else Outside. With a frame open: a terminal line
    /// aborts the frame (Outside, `ended` set); then the close test (Close, `ended` set); then
    /// the body tests (Body); else Outside and the frame stays open. `line` is copied when kept.
    [[nodiscard]] FrameStep feed(std::string_view line);

    /// Drops the open frame, for example when the engine dies or restarts, and returns it as
    /// aborted (no close); empty when no frame was open. Kinds and terminals are kept.
    std::optional<Frame> reset();

    /// True while a frame is open.
    [[nodiscard]] bool isOpen() const noexcept;

    /// The open frame so far; nullptr when none. Valid until the next feed or reset.
    [[nodiscard]] const Frame* current() const noexcept;

    /// Number of kinds added.
    [[nodiscard]] std::size_t kindCount() const noexcept;

    /// The kind at `index` (Frame::kind); nullptr when `index` is out of range.
    [[nodiscard]] const FrameKind* kind(std::size_t index) const noexcept;

  private:
    std::vector<FrameKind> kinds_{};
    std::vector<FrameLine> terminals_{};
    std::optional<Frame>   open_{};
};

}  // namespace gomo::parse
