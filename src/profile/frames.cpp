#include "gomo/profile/frames.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <regex>
#include <span>
#include <string_view>
#include <utility>
#include <variant>

#include "frame_pattern.hpp"
#include "gomo/profile/loader.hpp"

namespace gomo::profile {
namespace {

using Regex = std::shared_ptr<const std::regex>;

std::expected<Regex, std::string> compile(const FrameDef& def, std::string_view role,
                                          const std::string& pattern) {
    try {
        return std::make_shared<const std::regex>(pattern, std::regex::ECMAScript);
    } catch (const std::regex_error& e) {
        return std::unexpected(def.name + ": bad " + std::string(role) + " regex: " + e.what());
    }
}

parse::FrameLine regexLine(std::string name, Regex regex) {
    return parse::codeLine(std::move(name), [regex = std::move(regex)](std::string_view line) {
        return std::regex_search(line.begin(), line.end(), *regex);
    });
}

struct Capture {
    Field      field;
    std::regex regex;
};

std::optional<Value> captureValue(ArgType type, std::string_view text) {
    if (type != ArgType::Coords) return fieldValue(type, text);
    std::vector<Coord> coords;
    for (const auto& word : lex::splitLexemes(text)) {
        auto coord = fieldValue(ArgType::Coord, word.text);
        if (!coord) return std::nullopt;
        coords.push_back(std::get<Coord>(*coord));
    }
    if (coords.empty()) return std::nullopt;
    return Value{std::move(coords)};
}

std::optional<Value> captureLine(const Capture& capture, std::string_view line) {
    std::match_results<std::string_view::const_iterator> match;
    try {
        if (std::regex_search(line.begin(), line.end(), match, capture.regex) && match[1].matched) {
            return captureValue(capture.field.type,
                                std::string_view{match[1].first, match[1].second});
        }
    } catch (const std::regex_error&) {
        // A regex match can hit the implementation's complexity or stack limit.
    }
    return std::nullopt;
}

std::optional<Value> captureField(const Capture& capture, const parse::Frame& frame) {
    if (auto value = captureLine(capture, frame.open)) return value;
    for (const std::string& line : frame.body) {
        if (auto value = captureLine(capture, line)) return value;
    }
    return frame.close ? captureLine(capture, *frame.close) : std::nullopt;
}

SearchEvent mapFrame(const EventMap& map, std::span<const Capture> captures,
                     const parse::Frame& frame, std::optional<double> winrateScale) {
    std::string lines;
    for (std::size_t i = 0; i < frame.body.size(); ++i) {
        if (i > 0) lines += '\n';
        lines += frame.body[i];
    }
    std::vector<std::pair<std::string, Value>> fields;
    fields.reserve(frameFields().size() + captures.size());
    fields.emplace_back("open", Value{frame.open});
    fields.emplace_back("lines", Value{std::move(lines)});
    fields.emplace_back("close", Value{frame.close.value_or(std::string{})});
    for (const auto& capture : captures) {
        if (auto value = captureField(capture, frame)) {
            fields.emplace_back(capture.field.name, std::move(*value));
        }
    }
    SearchEvent event = toEvent(map, fields, winrateScale);
    if (auto* info = std::get_if<InfoEvent>(&event); info && !info->candidates.empty()) {
        const auto rank = info->candidates.front().rank;
        // ADR-01: lower-ranked candidates do not supply the search's best-line summary.
        if (rank && *rank > 1) {
            info->score.reset();
            info->principalVariation.clear();
        }
    }
    return event;
}

}  // namespace

std::expected<std::vector<parse::FrameKind>, std::string> userFrames(const Profile& profile) {
    std::vector<parse::FrameKind> kinds;
    kinds.reserve(profile.frames.size());
    for (const FrameDef& def : profile.frames) {
        if (auto valid = checkFrameDef(def); !valid) return std::unexpected(valid.error());
        // A Framer refuses a repeated kind name, which would shift Frame::kind off the profile.
        if (std::ranges::contains(kinds, def.name, &parse::FrameKind::name)) {
            return std::unexpected(def.name + ": frame name used twice");
        }
        auto open = compile(def, "open", def.open);
        if (!open) return std::unexpected(open.error());
        auto close = compile(def, "close", def.close);
        if (!close) return std::unexpected(close.error());
        parse::FrameKind kind{.name  = def.name,
                              .open  = regexLine(def.name + " open", std::move(*open)),
                              .body  = {},
                              .close = regexLine(def.name + " close", std::move(*close))};
        if (def.body) {
            auto body = compile(def, "body", *def.body);
            if (!body) return std::unexpected(body.error());
            kind.body.push_back(regexLine(def.name + " body", std::move(*body)));
        } else {
            kind.body.push_back(
                parse::codeLine(def.name + " body", [](std::string_view) { return true; }));
        }
        kinds.push_back(std::move(kind));
    }
    return kinds;
}

std::expected<FrameMapper, std::string> compileFrameMapper(const FrameDef&       def,
                                                           std::optional<double> winrateScale) {
    if (auto valid = checkFrameDef(def); !valid) return std::unexpected(valid.error());
    std::vector<Capture> captures;
    captures.reserve(def.fields.size());
    for (const FrameField& field : def.fields) {
        auto regex = detail::compileFieldPattern(field.pattern);
        if (!regex) {
            return std::unexpected(def.name + ": field '" + field.field.name +
                                   "': " + regex.error());
        }
        captures.push_back(Capture{field.field, std::move(*regex)});
    }
    return [map = def.map, captures = std::move(captures), winrateScale](
               const parse::Frame& frame) { return mapFrame(map, captures, frame, winrateScale); };
}

SearchEvent frameEvent(const FrameDef& def, const parse::Frame& frame) {
    if (auto mapper = compileFrameMapper(def)) return (*mapper)(frame);
    return mapFrame(def.map, {}, frame, std::nullopt);
}

}  // namespace gomo::profile
