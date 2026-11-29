// Turns definitions of the frozen pre-EP-06 extension module into profile definitions (test
// helper, not frozen): the old tests feed what the legacy loader read to gomo-cli's Session and
// protocols, and the EP-06 tests compare the two loaders on the same model.
#pragma once

#include "extension_file.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::cli::legacy_ext {

/// The same command as a profile::CommandDef (no doc).
[[nodiscard]] profile::CommandDef toProfile(const ExtCommandDef& def);

/// The same rule as a profile::ShapeDef: a Custom map with the rule's tag and no field table.
[[nodiscard]] profile::ShapeDef toProfile(const ExtParseRule& rule);

/// The commands and parse rules as a Profile (protocol empty); the entries are left out.
[[nodiscard]] profile::Profile toProfile(const Extensions& extensions);

}  // namespace gomo::cli::legacy_ext
