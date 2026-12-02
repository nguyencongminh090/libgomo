// Hand-written compact UTF-8 JSON writer for gomo_json (ADR-12). Pure, I/O-free, exception-free.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace gomo::json {

/// Streaming UTF-8 JSON writer producing compact RFC 8259 documents without exceptions or streams.
/// Callers must pair beginObject/endObject and beginArray/endArray and call key() only inside an
/// object immediately before a value.
class Writer {
  public:
    /// Starts an empty writer with optional initial byte capacity.
    explicit Writer(std::size_t reserveBytes = 0);

    /// Opens a JSON object (`{`).
    void beginObject();
    /// Closes the current JSON object (`}`).
    void endObject();
    /// Opens a JSON array (`[`).
    void beginArray();
    /// Closes the current JSON array (`]`).
    void endArray();

    /// Writes an escaped object key followed by `:`.
    void key(std::string_view name);

    /// Writes JSON `null`.
    void nullValue();
    /// Writes JSON `true` or `false`.
    void boolValue(bool value);
    /// Writes a signed 64-bit decimal integer.
    void intValue(std::int64_t value);
    /// Writes an unsigned 64-bit decimal integer.
    void uintValue(std::uint64_t value);
    /// Writes a finite double in shortest round-trip form, or `null` if NaN or infinite.
    void doubleValue(double value);
    /// Writes a UTF-8 string with JSON escaping for quotes, backslashes and control bytes.
    void stringValue(std::string_view value);

    /// Writes an object key and boolean value.
    void field(std::string_view name, bool value);
    /// Writes an object key and signed 64-bit integer value.
    void field(std::string_view name, std::int64_t value);
    /// Writes an object key and unsigned 64-bit integer value.
    void field(std::string_view name, std::uint64_t value);
    /// Writes an object key and finite double value (or `null` if non-finite).
    void field(std::string_view name, double value);
    /// Writes an object key and escaped UTF-8 string value.
    void field(std::string_view name, std::string_view value);

    /// Returns the accumulated JSON text.
    [[nodiscard]] std::string_view view() const noexcept { return out_; }
    /// Moves the accumulated JSON text out of the writer.
    [[nodiscard]] std::string take() && noexcept { return std::move(out_); }

  private:
    void prepareValue();
    void appendEscapedString(std::string_view text);

    std::string out_{};
    bool        needComma_{false};
    bool        expectValue_{false};
};

}  // namespace gomo::json
