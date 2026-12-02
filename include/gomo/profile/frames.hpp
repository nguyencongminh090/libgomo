// Profile frames compiled into Framer kinds (profile layer, ADR-05 rule 4, design EP-08): what an
// adapter adds to its per-engine parse::Framer, and the event a complete frame becomes.
// Protocol-neutral; the terminal tests that abort a frame are the protocol module's.
#pragma once

#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "gomo/core/search_event.hpp"
#include "gomo/parse/frame.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::profile {

/// Compiles every frame of `profile`, in profile order, into a parse::FrameKind named after it,
/// so Frame::kind of an assembled frame indexes `profile.frames` when these are the Framer's only
/// kinds. The structural patterns are compiled once; the tests may run on
/// several reader threads at once. Errors (a frame failing checkFrameDef, a name used twice, a
/// pattern that does not compile) name the first bad frame; nothing is thrown except
/// std::bad_alloc.
[[nodiscard]] std::expected<std::vector<parse::FrameKind>, std::string> userFrames(
    const Profile& profile);

/// Evaluates a frame's field rules and maps the result to one event.
using FrameMapper = std::function<SearchEvent(const parse::Frame&)>;

/// Builds a reusable mapper or returns an error naming the frame and invalid capture. Each rule
/// takes the first valid typed capture across the open line, body and close line. Missing or
/// invalid captures are omitted. For a ranked InfoEvent, only rank 1 may fill the best-line
/// score and principal variation. The mapper owns its data and is safe to call concurrently.
[[nodiscard]] std::expected<FrameMapper, std::string> compileFrameMapper(
    const FrameDef& def, std::optional<double> winrateScale = std::nullopt);

/// Maps one frame using its raw win rates. Uses the built-in fields alone if the capture
/// definitions are invalid. For repeated mapping or definition errors use compileFrameMapper.
[[nodiscard]] SearchEvent frameEvent(const FrameDef& def, const parse::Frame& frame);

}  // namespace gomo::profile
