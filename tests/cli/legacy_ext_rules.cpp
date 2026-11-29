// Frozen copy of the gomo-cli parse-rule code before GRAM-08 (test oracle, never edited).
#include "legacy_ext_rules.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <memory>
#include <regex>
#include <string>
#include <utility>
#include <variant>

#include "core/coord_notation.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "wiring/gomocup_protocol.hpp"

namespace gomo::cli::legacy {

namespace {

std::optional<std::int64_t> toInt(std::string_view text) noexcept {
    std::int64_t value = 0;
    auto [end, ec]     = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

std::optional<double> toDouble(std::string_view text) noexcept {
    // A digit is required so `inf` and `nan` are rejected, as by inferValue.
    if (!std::ranges::any_of(text, [](char c) { return c >= '0' && c <= '9'; })) return {};
    double value   = 0;
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

std::optional<bool> toBool(std::string_view text) noexcept {
    if (text == "true" || text == "1" || text == "yes" || text == "on") return true;
    if (text == "false" || text == "0" || text == "no" || text == "off") return false;
    return std::nullopt;
}

bool isProtected(std::string_view line) {
    return isTerminal(parse::parseGomocupLine(line)) ||
           std::holds_alternative<CustomEvent>(gomo::cli::parseAboutLine(line));
}

SearchEvent matchRules(const std::vector<ExtParseRule>& rules, std::string_view line) {
    if (isProtected(line)) return UnparsedEvent{std::string{line}};
    std::match_results<std::string_view::const_iterator> match;
    for (const ExtParseRule& rule : rules) {
        if (!std::regex_search(line.begin(), line.end(), match, *rule.regex)) continue;
        CustomEvent event{.tag = rule.tag};
        bool        fits = true;
        for (std::size_t i = 0; i < rule.fields.size() && fits; ++i) {
            const auto& group = match[i + 1];
            // An optional group that took no part becomes an empty string field.
            auto value = legacy::fieldValue(rule.fields[i].type,
                                            std::string_view{group.first, group.second});
            fits       = value.has_value();
            if (fits) event.fields.emplace_back(rule.fields[i].name, std::move(*value));
        }
        if (fits) return event;
    }
    return UnparsedEvent{std::string{line}};
}

}  // namespace

std::optional<Value> fieldValue(ExtType type, std::string_view text) {
    switch (type) {
    case ExtType::Int:
        if (auto v = toInt(text)) return Value{*v};
        return std::nullopt;
    case ExtType::Double:
        if (auto v = toDouble(text)) return Value{*v};
        return std::nullopt;
    case ExtType::Bool:
        if (auto v = toBool(text)) return Value{*v};
        return std::nullopt;
    case ExtType::Coord: {
        const auto spec = parseCoordSpec(text);
        if (!spec || spec->form != CoordSpec::Form::Xy) return std::nullopt;
        return Value{Coord{spec->column, spec->row}};
    }
    case ExtType::Coords: return std::nullopt;
    case ExtType::String: return Value{std::string(text)};
    }
    return std::nullopt;
}

parse::LineParser extensionLineParser(std::vector<ExtParseRule> rules) {
    if (rules.empty()) return {};
    // Immutable after this point: the reader threads of every stack share it.
    auto shared = std::make_shared<const std::vector<ExtParseRule>>(std::move(rules));
    return [shared](std::string_view line) { return matchRules(*shared, line); };
}

}  // namespace gomo::cli::legacy
