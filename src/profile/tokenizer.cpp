#include "gomo/profile/tokenizer.hpp"

#include <utility>

namespace gomo::profile {

namespace {

bool isSpace(char c) noexcept { return c == ' ' || c == '\t'; }

}  // namespace

std::expected<std::vector<Token>, ColumnError> tokenize(std::string_view line) {
    std::vector<Token> tokens;
    std::size_t        i = 0;
    while (true) {
        while (i < line.size() && isSpace(line[i])) ++i;
        if (i == line.size()) break;
        Token token{.text = {}, .column = static_cast<int>(i) + 1, .quoted = false};
        while (i < line.size() && !isSpace(line[i])) {
            if (line[i] != '"') {
                token.text += line[i++];
                continue;
            }
            const std::size_t open = i++;
            token.quoted           = true;
            while (i < line.size() && line[i] != '"') {
                if (line[i] == '\\' && i + 1 < line.size() &&
                    (line[i + 1] == '"' || line[i + 1] == '\\')) {
                    ++i;
                }
                token.text += line[i++];
            }
            if (i == line.size()) {
                return std::unexpected(
                    ColumnError{static_cast<int>(open) + 1, "unterminated quote"});
            }
            ++i;  // closing quote
        }
        tokens.push_back(std::move(token));
    }
    return tokens;
}

}  // namespace gomo::profile
