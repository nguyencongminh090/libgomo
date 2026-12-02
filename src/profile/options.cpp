#include "gomo/profile/options.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <type_traits>

namespace gomo::profile {

namespace {

constexpr std::string_view kValue = "{value}";

bool hasControl(std::string_view text) {
    return std::ranges::any_of(text, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
}

template <typename Number> bool validRange(const OptionSchema& schema) {
    const auto validBound = [](const std::optional<Value>& bound) {
        if (!bound) return true;
        const auto* value = std::get_if<Number>(&*bound);
        if constexpr (std::is_same_v<Number, double>) return value && std::isfinite(*value);
        else return value != nullptr;
    };
    return validBound(schema.min) && validBound(schema.max) &&
           (!schema.min || !schema.max ||
            std::get<Number>(*schema.min) <= std::get<Number>(*schema.max));
}

template <typename Number> bool inRange(const OptionSchema& schema, const Value& value) {
    const auto* number = std::get_if<Number>(&value);
    if (!number) return false;
    if constexpr (std::is_same_v<Number, double>) {
        if (!std::isfinite(*number)) return false;
    }
    return (!schema.min || *number >= std::get<Number>(*schema.min)) &&
           (!schema.max || *number <= std::get<Number>(*schema.max));
}

bool fits(const OptionSchema& schema, const Value& value) {
    switch (schema.type) {
    case OptionSchema::Type::Int:
        if (schema.name == kPvCountOption) {
            const auto* count = std::get_if<std::int64_t>(&value);
            if (!count || *count < 1) return false;
        }
        return inRange<std::int64_t>(schema, value);
    case OptionSchema::Type::Double: return inRange<double>(schema, value);
    case OptionSchema::Type::Bool: return std::holds_alternative<bool>(value);
    case OptionSchema::Type::String: {
        const auto* text = std::get_if<std::string>(&value);
        return text && !hasControl(*text);
    }
    }
    return false;
}

}  // namespace

const OptionDef* OptionTable::find(std::string_view name) const {
    const auto found = std::ranges::find_if(
        definitions, [name](const OptionDef& def) { return def.schema.name == name; });
    return found == definitions.end() ? nullptr : &*found;
}

std::expected<void, std::string> checkOptionDef(const OptionDef& def) {
    const auto& schema = def.schema;
    if (schema.name.empty()) return std::unexpected("missing option name");
    if (schema.name == kPvCountOption && schema.type != OptionSchema::Type::Int) {
        return std::unexpected("pvCount must be an int option");
    }
    switch (schema.type) {
    case OptionSchema::Type::Int:
        if (!validRange<std::int64_t>(schema)) return std::unexpected("invalid int range");
        if (schema.name == kPvCountOption && schema.max &&
            std::get<std::int64_t>(*schema.max) < 1) {
            return std::unexpected("pvCount maximum must be positive");
        }
        break;
    case OptionSchema::Type::Double:
        if (!validRange<double>(schema)) return std::unexpected("invalid double range");
        break;
    case OptionSchema::Type::Bool:
    case OptionSchema::Type::String:
        if (schema.min || schema.max) return std::unexpected("bounds require a numeric option");
        break;
    }
    if (schema.defaultValue && !fits(schema, *schema.defaultValue)) {
        return std::unexpected("default is outside the option's type or range");
    }
    const auto at = def.setter.find(kValue);
    if (hasControl(def.setter) || at == std::string::npos ||
        def.setter.find(kValue, at + kValue.size()) != std::string::npos) {
        return std::unexpected("setter must be a single line with exactly one {value}");
    }
    return {};
}

std::expected<std::string, std::string> optionLine(const OptionDef& def, const Value& value) {
    if (auto valid = checkOptionDef(def); !valid) return std::unexpected(valid.error());
    if (!fits(def.schema, value))
        return std::unexpected("value is outside the option's type or range");
    std::string line = def.setter;
    line.replace(line.find(kValue), kValue.size(), format(value));
    return line;
}

}  // namespace gomo::profile
