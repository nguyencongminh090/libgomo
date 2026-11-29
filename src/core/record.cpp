#include "gomo/core/record.hpp"

#include <cstddef>

namespace gomo::grammar {
namespace {

constexpr std::string_view kBlanks = " \t\r\n";

void skipBlanks(std::string_view& text) {
    while (!text.empty() && kBlanks.contains(text.front())) text.remove_prefix(1);
}

std::string_view trimBlanks(std::string_view text) {
    skipBlanks(text);
    while (!text.empty() && kBlanks.contains(text.back())) text.remove_suffix(1);
    return text;
}

const RecordKey* findKey(const RecordSpec& spec, std::string_view name) {
    for (const RecordKey& key : spec.keys) {
        if (key.name == name) return &key;
    }
    return nullptr;
}

void appendField(Record& record, const RecordSpec& spec, const RecordKey* key,
                 std::string_view name, std::string_view text) {
    if (key) {
        record.fields.push_back({name, text, lex::parseToken(key->kind, text)});
    } else if (spec.keepUnknown) {
        record.fields.push_back({name, text, std::nullopt});
    }
}

std::optional<Record> readBlankPairs(const RecordSpec& spec, std::string_view text) {
    const auto lexemes = lex::splitLexemes(text);
    if (spec.leadingKey && (lexemes.empty() || !findKey(spec, lexemes.front().text))) {
        return std::nullopt;
    }

    Record record;
    for (std::size_t i = 0; i + 1 < lexemes.size(); i += 2) {
        const auto  name = lexemes[i].text;
        const auto* key  = findKey(spec, name);
        if (key && key->kind == lex::TokenKind::Text) {
            appendField(record, spec, key, name, lex::restOfLine(text, lexemes[i + 1].column));
            break;
        }
        appendField(record, spec, key, name, lexemes[i + 1].text);
    }
    return record;
}

std::optional<Record> readDelimitedPairs(const RecordSpec& spec, std::string_view text) {
    Record record;
    bool   requireKnown = spec.leadingKey;
    for (const auto& field : lex::splitFields(text, spec.delimiter)) {
        if (field.text.empty()) continue;
        const auto  name = field.text.substr(0, field.text.find_first_of(kBlanks));
        const auto* key  = findKey(spec, name);
        if (requireKnown && !key) return std::nullopt;
        requireKnown = false;

        if (key) {
            appendField(record, spec, key, name, trimBlanks(field.text.substr(name.size())));
        } else {
            appendField(record, spec, nullptr, {}, field.text);
        }
    }
    if (requireKnown) return std::nullopt;
    return record;
}

std::optional<Record> readEqualsPairs(const RecordSpec& spec, std::string_view text) {
    const std::string_view delimiter = spec.delimiter;
    Record                 record;
    bool                   requireKnown = spec.leadingKey;
    while (!text.empty()) {
        std::size_t keyEnd = 0;
        while (keyEnd < text.size() && text[keyEnd] != '=' && text[keyEnd] != '"' &&
               !kBlanks.contains(text[keyEnd]) &&
               (delimiter.empty() || !text.substr(keyEnd).starts_with(delimiter))) {
            ++keyEnd;
        }
        if (keyEnd == 0 || keyEnd == text.size() || text[keyEnd] != '=') return std::nullopt;
        const auto  name = text.substr(0, keyEnd);
        const auto* key  = findKey(spec, name);
        if (requireKnown && !key) return std::nullopt;
        requireKnown = false;
        text.remove_prefix(keyEnd + 1);

        std::string_view value;
        if (text.starts_with('"')) {
            const auto close = text.find('"', 1);
            if (close == std::string_view::npos) return std::nullopt;
            value = text.substr(1, close - 1);
            text.remove_prefix(close + 1);
            const auto beforeBlanks = text.size();
            skipBlanks(text);
            if (!text.empty()) {
                if (delimiter.empty()) {
                    if (text.size() == beforeBlanks) return std::nullopt;
                } else {
                    if (!text.starts_with(delimiter)) return std::nullopt;
                    text.remove_prefix(delimiter.size());
                    skipBlanks(text);
                }
            }
        } else {
            const auto end = delimiter.empty() ? text.find_first_of(kBlanks) : text.find(delimiter);
            const auto raw = text.substr(0, end);
            value          = trimBlanks(raw);
            text.remove_prefix(raw.size());
            if (!text.empty()) {
                text.remove_prefix(delimiter.size());
                skipBlanks(text);
            }
        }
        appendField(record, spec, key, name, value);
    }
    if (requireKnown) return std::nullopt;
    return record;
}

}  // namespace

const RecordField* Record::find(std::string_view key) const {
    if (key.empty()) return nullptr;
    for (auto field = fields.rbegin(); field != fields.rend(); ++field) {
        if (field->key == key) return &*field;
    }
    return nullptr;
}

std::expected<void, std::string> checkRecordSpec(const RecordSpec& spec) {
    if (spec.delimiter.find_first_of(kBlanks) != std::string::npos) {
        return std::unexpected("the delimiter contains a blank");
    }
    constexpr std::string_view equalsSyntax = "=\"";
    if (spec.pairs == PairForm::Equals &&
        spec.delimiter.find_first_of(equalsSyntax) != std::string::npos) {
        return std::unexpected("the delimiter contains '=' or a quote");
    }

    for (std::size_t i = 0; i < spec.keys.size(); ++i) {
        const auto& name = spec.keys[i].name;
        if (name.empty()) return std::unexpected("a key name is empty");
        for (std::size_t j = 0; j < i; ++j) {
            if (spec.keys[j].name == name) {
                return std::unexpected("two keys are called '" + name + "'");
            }
        }
        if (name.find_first_of(kBlanks) != std::string::npos) {
            return std::unexpected("key '" + name + "' contains a blank");
        }
        if (spec.pairs == PairForm::Equals &&
            name.find_first_of(equalsSyntax) != std::string::npos) {
            return std::unexpected("key '" + name + "' contains '=' or a quote");
        }
        if (!spec.delimiter.empty() && name.contains(spec.delimiter)) {
            return std::unexpected("key '" + name + "' contains the delimiter");
        }
    }
    return {};
}

std::optional<Record> readRecord(const RecordSpec& spec, std::string_view text) {
    text = trimBlanks(text);
    if (spec.pairs == PairForm::Equals) return readEqualsPairs(spec, text);
    if (spec.delimiter.empty()) return readBlankPairs(spec, text);
    return readDelimitedPairs(spec, text);
}

}  // namespace gomo::grammar
