#include "gomo/gomocup/gomocup_profile.hpp"

#include <algorithm>
#include <memory>
#include <regex>
#include <utility>

#include "gomo/core/line_shape.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/parse/shape_parser.hpp"
#include "gomo/profile/shapes.hpp"

namespace gomo {

namespace {

// The terminal samples of the extension-file check (CLI-09); its wording is pinned by tests.
constexpr std::string_view kTerminalSamples[] = {
    "7,7",
    "0,0",
    "14,14",
    "19,19",
    "SWAP",
    "ERROR",
    "ERROR Unknown command: YXVCF",
    "ERROR No valid analyze move",
    R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")"};

}  // namespace

std::span<const std::string_view> gomocupTerminalSamples() { return kTerminalSamples; }

std::vector<profile::LoadError> dropGomocupTerminalShapes(profile::Profile& profile) {
    std::vector<profile::LoadError> errors;
    std::erase_if(profile.shapes, [&](const profile::ShapeDef& shape) {
        std::regex regex;
        try {
            regex = std::regex(shape.pattern, std::regex::ECMAScript);
        } catch (const std::regex_error&) { return false; }
        for (std::string_view line : kTerminalSamples) {
            if (!std::regex_search(line.begin(), line.end(), regex)) continue;
            errors.push_back(profile::LoadError{
                shape.source,
                "parse rule '" + shape.name + "' matches the Gomocup line '" + std::string(line) +
                    "' (a rule may not claim moves, SWAP, ERROR or the ABOUT reply)"});
            return true;
        }
        return false;
    });
    return errors;
}

std::expected<parse::LineParser, std::string> gomocupProfileParser(const profile::Profile& profile,
                                                                   parse::LineParser protect) {
    auto user = profile::userShapes(profile);
    if (!user) return std::unexpected(std::move(user.error()));
    if (user->empty()) return parse::LineParser{};
    using grammar::Tier;
    grammar::ShapeSet shapes;
    // ShapeSet::add only fails on a malformed shape; parserShape with a parser and userShapes'
    // custom shapes are well formed.
    static_cast<void>(shapes.add(Tier::Terminal,
                                 parse::parserShape("gomocup-terminal", [](std::string_view line) {
                                     auto event = parse::parseGomocupLine(line);
                                     if (isTerminal(event)) return event;
                                     return SearchEvent{UnparsedEvent{std::string{line}}};
                                 })));
    if (protect) {
        static_cast<void>(
            shapes.add(Tier::Terminal, parse::parserShape("protected", std::move(protect))));
    }
    for (grammar::LineShape& shape : *user) {
        static_cast<void>(shapes.add(Tier::User, std::move(shape)));
    }
    // Immutable after this point: every copy of the parser shares it.
    auto shared = std::make_shared<const grammar::ShapeSet>(std::move(shapes));
    return parse::LineParser{[shared](std::string_view line) {
        auto result = shared->match(line);
        if (result.tier == Tier::Terminal) return SearchEvent{UnparsedEvent{std::string{line}}};
        return std::move(result.event);
    }};
}

}  // namespace gomo
