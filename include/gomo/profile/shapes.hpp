// Profile shapes compiled into line shapes (profile layer, ADR-05 rule 5, design EP-08): what an
// adapter puts in Tier::User through its extraParser seam. Protocol-neutral; the guard that keeps
// a protocol's terminal lines from these shapes is the protocol module's (gomo_gomocup).
#pragma once

#include <expected>
#include <string>
#include <vector>

#include "gomo/core/line_shape.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::profile {

/// Compiles every shape of `profile`, in profile order, into a custom LineShape for Tier::User.
/// A shape matches a line when its pattern (ECMAScript) is found in it and every capture group
/// types with fieldValue. A group that took no part is typed as empty text for a Custom map (the
/// extension-file reading: a String field is `""`, any other type is no match) and left out for
/// Info and Message maps (toEvent skips it). A field that does not fit its type is no match, so
/// the next shape is tried. The typed fields then become an event through the shape's EventMap.
/// Each pattern is compiled once and shared by copies of the shape, which may match on several
/// reader threads at once. Errors (a shape failing checkShapeDef, a pattern that does not
/// compile, a capture-group count other than the field count) name the first bad shape; nothing
/// is thrown except std::bad_alloc.
[[nodiscard]] std::expected<std::vector<grammar::LineShape>, std::string> userShapes(
    const Profile& profile);

}  // namespace gomo::profile
