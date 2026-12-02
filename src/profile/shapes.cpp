#include "gomo/profile/shapes.hpp"

#include <memory>
#include <optional>
#include <regex>
#include <string_view>
#include <utility>

#include "gomo/profile/loader.hpp"

namespace gomo::profile {

std::expected<std::vector<grammar::LineShape>, std::string> userShapes(const Profile& profile) {
    std::vector<grammar::LineShape> shapes;
    shapes.reserve(profile.shapes.size());
    for (const ShapeDef& def : profile.shapes) {
        if (auto valid = checkShapeDef(def); !valid) return std::unexpected(valid.error());
        std::shared_ptr<const std::regex> regex;
        try {
            regex = std::make_shared<const std::regex>(def.pattern, std::regex::ECMAScript);
        } catch (const std::regex_error& e) {
            return std::unexpected(def.name + ": bad regex: " + e.what());
        }
        if (regex->mark_count() != def.fields.size()) {
            return std::unexpected(def.name + ": regex has " + std::to_string(regex->mark_count()) +
                                   " capture groups but " + std::to_string(def.fields.size()) +
                                   " fields");
        }
        grammar::LineMatcher matcher =
            [regex, fields = def.fields, map = def.map,
             scale = profile.winrateScale](std::string_view line) -> std::optional<SearchEvent> {
            std::match_results<std::string_view::const_iterator> match;
            if (!std::regex_search(line.begin(), line.end(), match, *regex)) return std::nullopt;
            std::vector<std::pair<std::string, Value>> typed;
            typed.reserve(fields.size());
            for (std::size_t i = 0; i < fields.size(); ++i) {
                const auto& group = match[i + 1];
                // Custom keeps the extension-file reading (empty text); Info and Message leave
                // the field out, so toEvent skips it.
                if (!group.matched && map.target != Target::Custom) continue;
                auto value =
                    fieldValue(fields[i].type, std::string_view{group.first, group.second});
                if (!value) return std::nullopt;
                typed.emplace_back(fields[i].name, std::move(*value));
            }
            return toEvent(map, typed, scale);
        };
        shapes.push_back(grammar::customShape(def.name, std::move(matcher)));
    }
    return shapes;
}

std::expected<FatalErrorMatcher, std::string> fatalErrorMatcher(const Profile& profile) {
    if (profile.fatalErrors.empty()) return FatalErrorMatcher{};
    std::vector<std::regex> compiled;
    compiled.reserve(profile.fatalErrors.size());
    for (const FatalErrorDef& def : profile.fatalErrors) {
        if (auto valid = checkFatalErrorDef(def); !valid) return std::unexpected(valid.error());
        try {
            compiled.emplace_back(def.pattern, std::regex::ECMAScript);
        } catch (const std::regex_error& e) {
            return std::unexpected("bad fatal regex: " + std::string(e.what()));
        }
    }
    auto shared = std::make_shared<const std::vector<std::regex>>(std::move(compiled));
    return FatalErrorMatcher{[shared](std::string_view line) {
        for (const std::regex& regex : *shared) {
            try {
                if (std::regex_search(line.begin(), line.end(), regex)) return true;
            } catch (const std::regex_error&) {
                // Avoid terminating the reader thread on regex complexity limits.
            }
        }
        return false;
    }};
}

}  // namespace gomo::profile
