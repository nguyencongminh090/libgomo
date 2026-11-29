#include "gomo/profile/frames.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <regex>
#include <string_view>
#include <utility>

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

SearchEvent frameEvent(const FrameDef& def, const parse::Frame& frame) {
    std::string lines;
    for (std::size_t i = 0; i < frame.body.size(); ++i) {
        if (i > 0) lines += '\n';
        lines += frame.body[i];
    }
    const std::pair<std::string, Value> fields[] = {
        {"open", Value{frame.open}},
        {"lines", Value{std::move(lines)}},
        {"close", Value{frame.close.value_or(std::string{})}},
    };
    return toEvent(def.map, fields);
}

}  // namespace gomo::profile
