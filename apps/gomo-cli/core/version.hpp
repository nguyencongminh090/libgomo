// Version of the gomo-cli app (app core layer).
#pragma once

#include <string_view>

namespace gomo::cli {

/// Returns the app version, which is the libgomo project version it was built with.
[[nodiscard]] std::string_view version() noexcept;

}  // namespace gomo::cli
