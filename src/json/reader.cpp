#include "gomo/json/reader.hpp"

#include <charconv>
#include <cmath>

namespace gomo::json {

std::optional<bool> JsonValue::asBool() const noexcept {
    if (const auto* value = std::get_if<bool>(&data)) return *value;
    return std::nullopt;
}

std::optional<std::int64_t> JsonValue::asInt() const noexcept {
    if (const auto* value = std::get_if<std::int64_t>(&data)) return *value;
    return std::nullopt;
}

std::optional<double> JsonValue::asDouble() const noexcept {
    if (const auto* value = std::get_if<double>(&data)) return *value;
    if (const auto* value = std::get_if<std::int64_t>(&data)) return static_cast<double>(*value);
    return std::nullopt;
}

std::optional<std::string_view> JsonValue::asString() const noexcept {
    if (const auto* value = std::get_if<std::string>(&data)) return std::string_view{*value};
    return std::nullopt;
}

const JsonValue::Array* JsonValue::asArray() const noexcept { return std::get_if<Array>(&data); }

const JsonValue::Object* JsonValue::asObject() const noexcept { return std::get_if<Object>(&data); }

const JsonValue* JsonValue::find(std::string_view key) const noexcept {
    const auto* object = asObject();
    if (!object) return nullptr;
    for (auto it = object->rbegin(); it != object->rend(); ++it) {
        if (it->first == key) return &it->second;
    }
    return nullptr;
}

namespace {

bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }

std::optional<std::uint32_t> hexNibble(char c) noexcept {
    if (c >= '0' && c <= '9') return static_cast<std::uint32_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<std::uint32_t>(10 + (c - 'a'));
    if (c >= 'A' && c <= 'F') return static_cast<std::uint32_t>(10 + (c - 'A'));
    return std::nullopt;
}

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

class Parser {
  public:
    Parser(std::string_view input, std::size_t maxDepth) noexcept
        : input_(input), maxDepth_(maxDepth) {}

    std::expected<JsonValue, JsonError> parseRoot() {
        skipWs();
        auto value = parseValue(0);
        if (!value) return value;
        skipWs();
        if (pos_ != input_.size()) {
            return fail(JsonErrorCode::SyntaxError, pos_, "unexpected trailing characters");
        }
        return value;
    }

  private:
    static std::unexpected<JsonError> fail(JsonErrorCode code, std::size_t offset,
                                           std::string message) {
        return std::unexpected(JsonError{code, offset, std::move(message)});
    }

    void skipWs() noexcept {
        while (pos_ < input_.size()) {
            const char c = input_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    std::expected<JsonValue, JsonError> parseValue(std::size_t depth) {
        skipWs();
        if (pos_ >= input_.size()) {
            return fail(JsonErrorCode::SyntaxError, pos_, "unexpected end of JSON input");
        }
        const char c = input_[pos_];
        switch (c) {
        case 'n': return parseLiteral("null", JsonValue{Null{}});
        case 't': return parseLiteral("true", JsonValue{true});
        case 'f': return parseLiteral("false", JsonValue{false});
        case '"': {
            auto text = parseString();
            if (!text) return std::unexpected(text.error());
            return JsonValue{std::move(*text)};
        }
        case '[': return parseArray(depth);
        case '{': return parseObject(depth);
        default:
            if (c == '-' || isDigit(c)) return parseNumber();
            return fail(JsonErrorCode::SyntaxError, pos_, "unexpected character in JSON value");
        }
    }

    std::expected<JsonValue, JsonError> parseLiteral(std::string_view literal, JsonValue result) {
        if (input_.substr(pos_, literal.size()) != literal) {
            return fail(JsonErrorCode::SyntaxError, pos_, "invalid JSON literal");
        }
        pos_ += literal.size();
        return result;
    }

    std::expected<std::uint32_t, JsonError> parseHex4() {
        if (pos_ + 4 > input_.size()) {
            return fail(JsonErrorCode::SyntaxError, pos_, "truncated \\u escape");
        }
        std::uint32_t code = 0;
        for (int i = 0; i < 4; ++i) {
            const auto nibble = hexNibble(input_[pos_ + static_cast<std::size_t>(i)]);
            if (!nibble) {
                return fail(JsonErrorCode::SyntaxError, pos_ + static_cast<std::size_t>(i),
                            "invalid hex digit in \\u escape");
            }
            code = (code << 4U) | *nibble;
        }
        pos_ += 4;
        return code;
    }

    std::expected<std::string, JsonError> parseString() {
        const std::size_t start = pos_;
        if (pos_ >= input_.size() || input_[pos_] != '"') {
            return fail(JsonErrorCode::SyntaxError, pos_, "expected '\"'");
        }
        ++pos_;
        std::string out;
        while (pos_ < input_.size()) {
            const char c = input_[pos_++];
            if (c == '"') return out;
            if (static_cast<unsigned char>(c) < 0x20U) {
                return fail(JsonErrorCode::SyntaxError, pos_ - 1,
                            "unescaped control character in JSON string");
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= input_.size()) {
                return fail(JsonErrorCode::SyntaxError, pos_, "truncated escape sequence");
            }
            const char esc = input_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                const std::size_t escPos = pos_ - 2;
                const auto        code   = parseHex4();
                if (!code) return std::unexpected(code.error());
                std::uint32_t cp = *code;
                if (cp >= 0xD800U && cp <= 0xDBFFU) {
                    if (pos_ + 2 > input_.size() || input_[pos_] != '\\' ||
                        input_[pos_ + 1] != 'u') {
                        return fail(JsonErrorCode::SyntaxError, escPos,
                                    "unpaired high UTF-16 surrogate");
                    }
                    pos_ += 2;
                    const auto low = parseHex4();
                    if (!low) return std::unexpected(low.error());
                    if (*low < 0xDC00U || *low > 0xDFFFU) {
                        return fail(JsonErrorCode::SyntaxError, escPos,
                                    "invalid low UTF-16 surrogate");
                    }
                    cp = 0x10000U + ((cp - 0xD800U) << 10U) + (*low - 0xDC00U);
                } else if (cp >= 0xDC00U && cp <= 0xDFFFU) {
                    return fail(JsonErrorCode::SyntaxError, escPos,
                                "unpaired low UTF-16 surrogate");
                }
                appendUtf8(out, cp);
                break;
            }
            default:
                return fail(JsonErrorCode::SyntaxError, pos_ - 1, "unknown JSON escape sequence");
            }
        }
        return fail(JsonErrorCode::SyntaxError, start, "unterminated JSON string");
    }

    std::expected<JsonValue, JsonError> parseNumber() {
        const std::size_t start = pos_;
        if (input_[pos_] == '-') ++pos_;
        if (pos_ >= input_.size() || !isDigit(input_[pos_])) {
            return fail(JsonErrorCode::SyntaxError, pos_, "expected digit in JSON number");
        }
        if (input_[pos_] == '0') {
            ++pos_;
            if (pos_ < input_.size() && isDigit(input_[pos_])) {
                return fail(JsonErrorCode::SyntaxError, pos_, "leading zero in JSON number");
            }
        } else {
            while (pos_ < input_.size() && isDigit(input_[pos_])) ++pos_;
        }

        bool isFloat = false;
        if (pos_ < input_.size() && input_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            if (pos_ >= input_.size() || !isDigit(input_[pos_])) {
                return fail(JsonErrorCode::SyntaxError, pos_, "expected digit after decimal point");
            }
            while (pos_ < input_.size() && isDigit(input_[pos_])) ++pos_;
        }
        if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) ++pos_;
            if (pos_ >= input_.size() || !isDigit(input_[pos_])) {
                return fail(JsonErrorCode::SyntaxError, pos_, "expected digit in exponent");
            }
            while (pos_ < input_.size() && isDigit(input_[pos_])) ++pos_;
        }

        const char* const begin = input_.data() + start;
        const char* const end   = input_.data() + pos_;
        if (!isFloat) {
            std::int64_t value = 0;
            const auto   res   = std::from_chars(begin, end, value);
            if (res.ec == std::errc{} && res.ptr == end) return JsonValue{value};
        }
        double     value = 0.0;
        const auto res   = std::from_chars(begin, end, value);
        if (res.ec != std::errc{} || res.ptr != end || !std::isfinite(value)) {
            return fail(JsonErrorCode::SyntaxError, start, "JSON number out of range");
        }
        return JsonValue{value};
    }

    std::expected<JsonValue, JsonError> parseArray(std::size_t depth) {
        if (depth >= maxDepth_) {
            return fail(JsonErrorCode::DepthExceeded, pos_, "JSON nesting depth exceeded");
        }
        ++pos_;  // '['
        JsonValue::Array items;
        skipWs();
        if (pos_ < input_.size() && input_[pos_] == ']') {
            ++pos_;
            return JsonValue{std::move(items)};
        }
        while (true) {
            auto elem = parseValue(depth + 1);
            if (!elem) return elem;
            items.push_back(std::move(*elem));
            skipWs();
            if (pos_ >= input_.size()) {
                return fail(JsonErrorCode::SyntaxError, pos_, "unterminated JSON array");
            }
            if (input_[pos_] == ']') {
                ++pos_;
                return JsonValue{std::move(items)};
            }
            if (input_[pos_] != ',') {
                return fail(JsonErrorCode::SyntaxError, pos_, "expected ',' or ']' in JSON array");
            }
            ++pos_;
        }
    }

    std::expected<JsonValue, JsonError> parseObject(std::size_t depth) {
        if (depth >= maxDepth_) {
            return fail(JsonErrorCode::DepthExceeded, pos_, "JSON nesting depth exceeded");
        }
        ++pos_;  // '{'
        JsonValue::Object entries;
        skipWs();
        if (pos_ < input_.size() && input_[pos_] == '}') {
            ++pos_;
            return JsonValue{std::move(entries)};
        }
        while (true) {
            skipWs();
            if (pos_ >= input_.size() || input_[pos_] != '"') {
                return fail(JsonErrorCode::SyntaxError, pos_, "expected string key in JSON object");
            }
            auto key = parseString();
            if (!key) return std::unexpected(key.error());
            skipWs();
            if (pos_ >= input_.size() || input_[pos_] != ':') {
                return fail(JsonErrorCode::SyntaxError, pos_, "expected ':' after object key");
            }
            ++pos_;
            auto val = parseValue(depth + 1);
            if (!val) return val;
            entries.emplace_back(std::move(*key), std::move(*val));
            skipWs();
            if (pos_ >= input_.size()) {
                return fail(JsonErrorCode::SyntaxError, pos_, "unterminated JSON object");
            }
            if (input_[pos_] == '}') {
                ++pos_;
                return JsonValue{std::move(entries)};
            }
            if (input_[pos_] != ',') {
                return fail(JsonErrorCode::SyntaxError, pos_, "expected ',' or '}' in JSON object");
            }
            ++pos_;
        }
    }

    std::string_view input_;
    std::size_t      pos_{0};
    std::size_t      maxDepth_;
};

}  // namespace

std::expected<JsonValue, JsonError> parse(std::string_view text, std::size_t maxDepth) {
    Parser parser{text, maxDepth};
    return parser.parseRoot();
}

}  // namespace gomo::json
