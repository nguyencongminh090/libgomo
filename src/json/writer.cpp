#include "gomo/json/writer.hpp"

#include <charconv>
#include <cmath>

namespace gomo::json {

Writer::Writer(std::size_t reserveBytes) {
    if (reserveBytes > 0) out_.reserve(reserveBytes);
}

void Writer::prepareValue() {
    if (needComma_ && !expectValue_) out_.push_back(',');
}

void Writer::appendEscapedString(std::string_view text) {
    static constexpr char kHex[] = "0123456789abcdef";
    out_.push_back('"');
    for (const char ch : text) {
        const auto byte = static_cast<unsigned char>(ch);
        switch (byte) {
        case '"': out_ += "\\\""; break;
        case '\\': out_ += "\\\\"; break;
        case '\b': out_ += "\\b"; break;
        case '\f': out_ += "\\f"; break;
        case '\n': out_ += "\\n"; break;
        case '\r': out_ += "\\r"; break;
        case '\t': out_ += "\\t"; break;
        default:
            if (byte < 0x20U) {
                out_ += "\\u00";
                out_.push_back(kHex[(byte >> 4U) & 0x0FU]);
                out_.push_back(kHex[byte & 0x0FU]);
            } else {
                out_.push_back(ch);
            }
            break;
        }
    }
    out_.push_back('"');
}

void Writer::beginObject() {
    prepareValue();
    out_.push_back('{');
    needComma_   = false;
    expectValue_ = false;
}

void Writer::endObject() {
    out_.push_back('}');
    needComma_   = true;
    expectValue_ = false;
}

void Writer::beginArray() {
    prepareValue();
    out_.push_back('[');
    needComma_   = false;
    expectValue_ = false;
}

void Writer::endArray() {
    out_.push_back(']');
    needComma_   = true;
    expectValue_ = false;
}

void Writer::key(std::string_view name) {
    if (needComma_) out_.push_back(',');
    appendEscapedString(name);
    out_.push_back(':');
    needComma_   = false;
    expectValue_ = true;
}

void Writer::nullValue() {
    prepareValue();
    out_ += "null";
    needComma_   = true;
    expectValue_ = false;
}

void Writer::boolValue(bool value) {
    prepareValue();
    out_ += value ? "true" : "false";
    needComma_   = true;
    expectValue_ = false;
}

void Writer::intValue(std::int64_t value) {
    prepareValue();
    char       buf[32];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value);
    out_.append(buf, static_cast<std::size_t>(res.ptr - buf));
    needComma_   = true;
    expectValue_ = false;
}

void Writer::uintValue(std::uint64_t value) {
    prepareValue();
    char       buf[32];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value);
    out_.append(buf, static_cast<std::size_t>(res.ptr - buf));
    needComma_   = true;
    expectValue_ = false;
}

void Writer::doubleValue(double value) {
    if (!std::isfinite(value)) {
        nullValue();
        return;
    }
    prepareValue();
    // Normalize -0.0 so JSON always emits plain 0.
    if (value == 0.0) value = 0.0;
    char       buf[64];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value, std::chars_format::general);
    out_.append(buf, static_cast<std::size_t>(res.ptr - buf));
    needComma_   = true;
    expectValue_ = false;
}

void Writer::stringValue(std::string_view value) {
    prepareValue();
    appendEscapedString(value);
    needComma_   = true;
    expectValue_ = false;
}

void Writer::field(std::string_view name, bool value) {
    key(name);
    boolValue(value);
}

void Writer::field(std::string_view name, std::int64_t value) {
    key(name);
    intValue(value);
}

void Writer::field(std::string_view name, std::uint64_t value) {
    key(name);
    uintValue(value);
}

void Writer::field(std::string_view name, double value) {
    key(name);
    doubleValue(value);
}

void Writer::field(std::string_view name, std::string_view value) {
    key(name);
    stringValue(value);
}

}  // namespace gomo::json
