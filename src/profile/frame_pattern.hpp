#pragma once

#include <expected>
#include <regex>
#include <string>

namespace gomo::profile::detail {

inline std::expected<std::regex, std::string> compileFieldPattern(const std::string& pattern) {
    try {
        std::regex regex(pattern, std::regex::ECMAScript);
        if (regex.mark_count() != 1) {
            return std::unexpected("regex must have exactly one capture group");
        }
        return regex;
    } catch (const std::regex_error& e) {
        return std::unexpected("bad regex: " + std::string(e.what()));
    }
}

}  // namespace gomo::profile::detail
