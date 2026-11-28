#include "core/text_escape.hpp"

#include <format>

namespace gomo::cli {

namespace {

unsigned char byteAt(std::string_view text, std::size_t i) {
    return static_cast<unsigned char>(text[i]);
}

// Length of the valid UTF-8 sequence starting at `i`, or 0 when the byte starts none. Overlong
// forms, surrogates and code points above U+10FFFF are invalid (RFC 3629 section 4), so an
// overlong C1 cannot slip through as a "valid" sequence.
std::size_t sequenceLength(std::string_view text, std::size_t i) {
    const unsigned char lead = byteAt(text, i);
    if (lead < 0x80U) return 1;
    std::size_t   length = 0;
    unsigned char low    = 0x80U;
    unsigned char high   = 0xBFU;
    if (lead >= 0xC2U && lead <= 0xDFU) {
        length = 2;
    } else if (lead >= 0xE0U && lead <= 0xEFU) {
        length = 3;
        if (lead == 0xE0U) low = 0xA0U;
        if (lead == 0xEDU) high = 0x9FU;
    } else if (lead >= 0xF0U && lead <= 0xF4U) {
        length = 4;
        if (lead == 0xF0U) low = 0x90U;
        if (lead == 0xF4U) high = 0x8FU;
    } else {
        return 0;
    }
    if (text.size() - i < length) return 0;
    for (std::size_t k = 1; k < length; ++k) {
        const unsigned char next = byteAt(text, i + k);
        if (k == 1 ? (next < low || next > high) : (next < 0x80U || next > 0xBFU)) return 0;
    }
    return length;
}

}  // namespace

std::string escapeControls(std::string_view text, std::size_t maxChars) {
    std::string out;
    out.reserve(text.size());
    std::size_t chars = 0;  // code points in `out`
    std::size_t keep  = 0;  // size of `out` at the last boundary that leaves room for the `…`
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char byte   = byteAt(text, i);
        const std::size_t   length = sequenceLength(text, i);
        const bool          c1     = length == 2 && byte == 0xC2U && byteAt(text, i + 1) <= 0x9FU;
        if (length == 0 || byte < 0x20U || byte == 0x7FU || c1) {
            const std::size_t count = length == 0 ? 1 : length;
            for (std::size_t k = 0; k < count; ++k) {
                out += std::format("\\x{:02X}", static_cast<unsigned>(byteAt(text, i + k)));
            }
            chars += 4 * count;
            i += count;
        } else {
            out.append(text.substr(i, length));
            ++chars;
            i += length;
        }
        if (chars > maxChars) {
            out.resize(keep);
            out += "…";
            return out;
        }
        if (chars < maxChars) keep = out.size();
    }
    return out;
}

}  // namespace gomo::cli
