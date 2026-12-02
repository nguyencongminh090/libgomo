// Hand-written RFC 8259 JSON reader for gomo_json (ADR-12). Pure, I/O-free, exception-free.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gomo/json/error.hpp"

namespace gomo::json {

/// Tag representing JSON `null` in a parsed JsonValue.
struct Null {
    /// All Null values compare equal.
    constexpr bool operator==(const Null&) const = default;
};

/// One parsed JSON value: null, bool, int64, double, string, array or object.
/// Numbers without a fraction or exponent that fit in int64 are stored as int64; all other finite
/// numbers are stored as double. Object entries preserve order; lookup returns the last entry for
/// a duplicate key.
struct JsonValue {
    /// Ordered sequence of JSON elements.
    using Array = std::vector<JsonValue>;
    /// Ordered sequence of key/value pairs of a JSON object.
    using Object = std::vector<std::pair<std::string, JsonValue>>;
    /// Underlying variant holding the concrete JSON value.
    using Storage = std::variant<Null, bool, std::int64_t, double, std::string, Array, Object>;

    Storage data{Null{}};  ///< The stored JSON value.

    /// Constructs JSON `null`.
    JsonValue() = default;
    /// Constructs from any supported Storage alternative.
    explicit JsonValue(Storage value) noexcept : data(std::move(value)) {}

    /// True if this value is JSON `null`.
    [[nodiscard]] bool isNull() const noexcept { return std::holds_alternative<Null>(data); }
    /// True if this value is a JSON boolean.
    [[nodiscard]] bool isBool() const noexcept { return std::holds_alternative<bool>(data); }
    /// True if this value is stored as an exact int64.
    [[nodiscard]] bool isInt() const noexcept { return std::holds_alternative<std::int64_t>(data); }
    /// True if this value is stored as a double.
    [[nodiscard]] bool isDouble() const noexcept { return std::holds_alternative<double>(data); }
    /// True if this value is any JSON number (int64 or double).
    [[nodiscard]] bool isNumber() const noexcept { return isInt() || isDouble(); }
    /// True if this value is a JSON string.
    [[nodiscard]] bool isString() const noexcept {
        return std::holds_alternative<std::string>(data);
    }
    /// True if this value is a JSON array.
    [[nodiscard]] bool isArray() const noexcept { return std::holds_alternative<Array>(data); }
    /// True if this value is a JSON object.
    [[nodiscard]] bool isObject() const noexcept { return std::holds_alternative<Object>(data); }

    /// Returns the boolean value, or empty if not a boolean.
    [[nodiscard]] std::optional<bool> asBool() const noexcept;
    /// Returns the int64 value, or empty if not stored as an exact integer.
    [[nodiscard]] std::optional<std::int64_t> asInt() const noexcept;
    /// Returns the numeric value as a double (accepting int64 or double), or empty otherwise.
    [[nodiscard]] std::optional<double> asDouble() const noexcept;
    /// Returns the string view, or empty if not a string.
    [[nodiscard]] std::optional<std::string_view> asString() const noexcept;
    /// Returns a pointer to the array elements, or nullptr if not an array.
    [[nodiscard]] const Array* asArray() const noexcept;
    /// Returns a pointer to the object entries, or nullptr if not an object.
    [[nodiscard]] const Object* asObject() const noexcept;

    /// Looks up `key` in a JSON object (last entry wins), or returns nullptr if absent or not an
    /// object.
    [[nodiscard]] const JsonValue* find(std::string_view key) const noexcept;

    /// Deep structural equality.
    bool operator==(const JsonValue&) const = default;
};

/// Maximum nesting depth accepted by parse() to guard against stack exhaustion.
inline constexpr std::size_t kMaxNestingDepth = 64;

/// Parses one UTF-8 RFC 8259 JSON document. Rejects trailing tokens, unescaped control bytes,
/// invalid escapes or lone UTF-16 surrogates, non-finite numbers and nesting deeper than
/// `maxDepth`. Never throws.
[[nodiscard]] std::expected<JsonValue, JsonError> parse(std::string_view text,
                                                        std::size_t maxDepth = kMaxNestingDepth);

}  // namespace gomo::json
