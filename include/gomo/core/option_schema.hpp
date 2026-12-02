#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "gomo/core/value.hpp"

namespace gomo {

/// Metadata for a named engine setting (ADR-08).
struct OptionSchema {
    /// The scalar Value alternative accepted by the option.
    enum class Type {
        Int,     ///< std::int64_t.
        Double,  ///< Finite double.
        Bool,    ///< bool.
        String,  ///< std::string without control characters.
    };

    std::string          name{};           ///< Case-sensitive application name.
    Type                 type{Type::Int};  ///< Exact Value type, without coercion.
    std::optional<Value> min{};            ///< Inclusive lower bound for a numeric option.
    std::optional<Value> max{};            ///< Inclusive upper bound for a numeric option.
    std::optional<Value> defaultValue{};   ///< Declared engine default, for introspection.
};

/// Standard integer option for the number of principal variations to report (one or more).
inline constexpr std::string_view kPvCountOption = "pvCount";

/// Standard per-search option for excluded root moves (std::vector<Coord>, full replace, ADR-09).
inline constexpr std::string_view kRootExclusionsOption = "rootExclusions";

}  // namespace gomo
