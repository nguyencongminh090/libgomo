// Record slots (core): flat key-value text inside one line, read as typed fields (ADR-04 rule 2).
// Covers the observed engine forms `depth 10-12 ev 34 pv ...`, `Depth 5-6 | Eval 0 | ...` and the
// ABOUT reply `name="...", version="..."`. Pure; no I/O.
#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gomo/core/token.hpp"

namespace gomo::grammar {

/// How a key and its value are written in a record.
enum class PairForm {
    Blank,  ///< `key value`: the key is the first word; blanks separate it from the value.
    Equals  ///< `key=value` or `key="value"`; a quoted value may hold blanks and the delimiter.
};

/// A key the record reads as a typed value.
struct RecordKey {
    std::string    name{};                      ///< The key as written; case-sensitive.
    lex::TokenKind kind{lex::TokenKind::Text};  ///< How its value is read (lex::parseToken).
};

/// The parameters of a Record: pair form, field delimiter, known keys. Plain data.
struct RecordSpec {
    PairForm pairs{PairForm::Blank};  ///< How each key and its value are written.
    /// Text between fields, such as `|` or `,`, with optional blanks around it; empty means
    /// fields are separated by blanks only.
    std::string            delimiter{};
    std::vector<RecordKey> keys{};  ///< Known keys, read as typed values.
    bool keepUnknown{false};        ///< Keep unknown fields untyped instead of skipping.
    bool leadingKey{false};         ///< The first field must have a known key.
};

/// One field of a record. The views point into the text given to readRecord (for a Record slot,
/// into the line given to the matcher) and are valid only while that text is.
struct RecordField {
    /// The key as written; empty for a kept `key value` field of a delimited record whose first
    /// word is not a known key (for example a rank tag `(1) 34` or a bare path `E5 B2`).
    std::string_view key{};
    /// The value as written, blanks trimmed and quotes removed; the whole field when `key` is
    /// empty.
    std::string_view text{};
    /// The typed value of a known key; empty for an unknown key or a value its kind rejects.
    std::optional<lex::Token> value{};

    /// Compares key, text and value.
    bool operator==(const RecordField&) const = default;
};

/// The fields of one record, in line order.
struct Record {
    std::vector<RecordField> fields{};  ///< Known fields, and kept unknown ones, in line order.

    /// The last field whose key is `key`, since a repeated key updates the earlier one; nullptr
    /// when there is none or `key` is empty.
    [[nodiscard]] const RecordField* find(std::string_view key) const;

    /// The typed value of find(key) when it holds a `T`; nullptr otherwise, including when the
    /// value was rejected by its kind.
    template <class T> [[nodiscard]] const T* get(std::string_view key) const {
        const RecordField* field = find(key);
        return field && field->value ? std::get_if<T>(&field->value->value) : nullptr;
    }

    /// Compares the fields.
    bool operator==(const Record&) const = default;
};

/// Checks that `spec` is well formed; the error is a one-line reason.
[[nodiscard]] std::expected<void, std::string> checkRecordSpec(const RecordSpec& spec);

/// Reads `text` as a record of `spec` (which should pass checkRecordSpec). Empty when the text
/// does not fit: a malformed `key=value` field, or a first field without a known key when
/// `spec.leadingKey` is set. Values a known key's kind rejects do not make it fail.
[[nodiscard]] std::optional<Record> readRecord(const RecordSpec& spec, std::string_view text);

}  // namespace gomo::grammar
