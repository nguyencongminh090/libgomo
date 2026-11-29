#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "gomo/core/coord.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/parse/frame.hpp"

namespace gomo::parse {

/// First line of a GTP response: `=<id> body` or `?<id> body`. Later body lines and the blank
/// terminator belong to the adapter. Every parser here is pure and total: it never throws.
struct GtpResponseHeader {
    bool               ok{};  ///< `=` is true, `?` is false.
    std::optional<int> id{};  ///< The command id echoed by the engine, if any.
    std::string body{};       ///< Rest of the line, one leading space and trailing blanks removed.

    bool operator==(const GtpResponseHeader&) const = default;
};

/// Returns nothing when the line does not start with `=` or `?`, or the id has more than 9 digits.
[[nodiscard]] std::optional<GtpResponseHeader> parseGtpResponseHeader(std::string_view line);

/// The vertex `pass`.
struct GtpPass {
    constexpr bool operator==(const GtpPass&) const = default;
};
/// The vertex `resign`.
struct GtpResign {
    constexpr bool operator==(const GtpResign&) const = default;
};
/// A parsed GTP vertex: a pass, a resignation or a board point (0-based, origin top-left).
using GtpVertex = std::variant<GtpPass, GtpResign, Coord>;

/// GTP vertex on a `width` x `height` board: `D4`, `j10`, `AA3` (columns skip I, rows count
/// from the bottom), the machine form `(x,y)` (0-based, origin top-left), `pass` or `resign`.
/// Returns nothing for anything else, including points outside the board.
[[nodiscard]] std::optional<GtpVertex> parseGtpVertex(std::string_view text, int width, int height);

/// Inverse of parseGtpVertex for a point; nothing when the point is outside the board or the
/// board is wider than 625 columns (the engine switches to the machine form there).
[[nodiscard]] std::optional<std::string> formatGtpVertex(Coord coord, int width, int height);

/// Parses one `info ...` line of `kata-analyze` or `lz-analyze` into an InfoEvent. Each `info`
/// entry becomes a Candidate in printed order (`move`, empty for pass; `visits`; `winrate`, 0..1
/// when `utility` is present else divided by 10000 and omitted outside 0..1; `order` + 1 as rank;
/// `pv`, stopping at pass, `pvVisits`, `pvEdgeVisits` or the next `info`). Summary `nodes` and
/// `score` stay empty; summary `principalVariation` comes from rank 1 (or the first entry when no
/// entry carries `order`). Score fields are ignored (KataGomo stores draw rate there). A non-info
/// line or broken first entry gives UnparsedEvent; a broken later entry keeps earlier candidates.
[[nodiscard]] SearchEvent parseGtpAnalyzeLine(std::string_view line, int width, int height);

/// The GTP reply envelope as a frame kind named `gtp-reply`: open is a line
/// parseGtpResponseHeader accepts, body is any non-empty line, close is the empty line. Only an
/// exactly empty line closes: a line of blanks is body, as GtpEngine reads replies today.
/// Which command a reply answers, and Busy, stay adapter state (ADR-04 rule 5).
[[nodiscard]] FrameKind gtpReplyFrame();

/// A GTP reply read from one frame of gtpReplyFrame.
struct GtpReply {
    bool               ok{};    ///< `=` is true, `?` is false.
    std::optional<int> id{};    ///< The command id echoed by the engine, if any.
    std::string        text{};  ///< Header body, then each body line, joined by `\n`.

    /// Compares every field.
    bool operator==(const GtpReply&) const = default;
};

/// Reads `frame` as a GTP reply: header fields from parseGtpResponseHeader(frame.open), then
/// the text. The text starts as the header body; each body line is appended after a `\n`,
/// except that no `\n` is written while the text is still empty. Empty when `frame.open` is not
/// a header. Reads an aborted frame too; check Frame::complete.
[[nodiscard]] std::optional<GtpReply> readGtpReply(const Frame& frame);

}  // namespace gomo::parse
