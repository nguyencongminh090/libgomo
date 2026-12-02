// JSON error reporting for the gomo_json layer (ADR-12): no exceptions; every reader returns
// std::expected<T, JsonError>.
#pragma once

#include <cstddef>
#include <string>

namespace gomo::json {

/// Category of failure when reading or decoding a JSON document.
enum class JsonErrorCode {
    SyntaxError,         ///< Input is not valid RFC 8259 JSON.
    DepthExceeded,       ///< Nesting exceeded the reader's depth limit.
    UnsupportedVersion,  ///< schemaVersion is present and does not match kSchemaVersion.
    TypeMismatch,        ///< A JSON value has the wrong JSON type for the target field.
    MissingField,        ///< A required object key is absent.
    InvalidValue,        ///< A typed value violates domain rules (e.g. out-of-range or bad enum).
};

/// Describes why reading or decoding a JSON document failed.
struct JsonError {
    JsonErrorCode code{JsonErrorCode::SyntaxError};  ///< Machine-readable error category.
    std::size_t   offset{};                          ///< Byte offset in input (0 if schema error).
    std::string   message{};                         ///< Human-readable explanation.

    /// Compares code, offset and message.
    bool operator==(const JsonError&) const = default;
};

}  // namespace gomo::json
