#include "core/version.hpp"

namespace gomo::cli {

std::string_view version() noexcept { return GOMO_CLI_VERSION; }

}  // namespace gomo::cli
