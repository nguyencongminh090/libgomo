// The one escape rule for engine text shown on the terminal (app core layer, CLI-07 and CLI-13):
// the console, the status bar's engine name and its error text all go through it, so an engine
// line holding ESC or a C1 control cannot move the cursor or restyle the terminal.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace gomo::cli {

/// Returns `text` with every control byte shown as `\xNN` (two upper-case hex digits).
/// Escaped: C0 controls (below 0x20), DEL (0x7F), a UTF-8 encoded C1 control (U+0080-U+009F,
/// shown byte by byte, e.g. `\xC2\x9B`) and every byte that is not part of a valid UTF-8
/// sequence (a raw 8-bit C1 byte, a lone continuation, a truncated or overlong sequence). Valid
/// UTF-8 text passes through unchanged, and so does a backslash, so escaping twice changes
/// nothing. When the result would exceed `maxChars` characters (code points, an escape counting
/// as its four), it is cut at a character or escape boundary and ends with `…`, keeping the
/// whole within `maxChars`; `maxChars` should be at least 1.
[[nodiscard]] std::string escapeControls(std::string_view text,
                                         std::size_t      maxChars = std::string_view::npos);

}  // namespace gomo::cli
