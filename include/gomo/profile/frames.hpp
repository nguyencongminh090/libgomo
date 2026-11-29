// Profile frames compiled into Framer kinds (profile layer, ADR-05 rule 4, design EP-08): what an
// adapter adds to its per-engine parse::Framer, and the event a complete frame becomes.
// Protocol-neutral; the terminal tests that abort a frame are the protocol module's.
#pragma once

#include <expected>
#include <string>
#include <vector>

#include "gomo/core/search_event.hpp"
#include "gomo/parse/frame.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::profile {

/// Compiles every frame of `profile`, in profile order, into a parse::FrameKind named after it,
/// so Frame::kind of an assembled frame indexes `profile.frames` when these are the Framer's only
/// kinds. Each pattern is compiled once and shared by copies of the kind; the tests may run on
/// several reader threads at once. Errors (a frame failing checkFrameDef, a name used twice, a
/// pattern that does not compile) name the first bad frame; nothing is thrown except
/// std::bad_alloc.
[[nodiscard]] std::expected<std::vector<parse::FrameKind>, std::string> userFrames(
    const Profile& profile);

/// The event `frame` stands for under `def`'s map, from the fields of frameFields(): `open`,
/// `lines` (the body joined by `\n`) and `close` (empty for an aborted frame, which a caller
/// normally parses line by line instead). Pure; safe on any thread.
[[nodiscard]] SearchEvent frameEvent(const FrameDef& def, const parse::Frame& frame);

}  // namespace gomo::profile
