// Splits a command line into words (app core layer). Shared by the command parser and, from
// CLI-09, the extension file reader (planning gomo-cli, "Extension file").
#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace gomo::cli {

/// A rejected line: where it went wrong and why. Shown inline under the command line.
struct ParseError {
    int         column{};  ///< 1-based byte column in the line; one past the end when missing.
    std::string text{};    ///< Short message for the user.

    /// Compares column and text.
    bool operator==(const ParseError&) const = default;
};

/// One word of a line.
struct Token {
    std::string text{};    ///< The word with its quotes removed.
    int         column{};  ///< 1-based byte column where the word starts.
    bool        quoted{};  ///< True when any part was quoted: the word is always plain text.

    /// Compares text, column and quoted.
    bool operator==(const Token&) const = default;
};

/// Splits `line` at spaces and tabs. A `"` anywhere in a word starts a quoted part that runs to
/// the next `"` and may hold spaces (`name="INFO VCTHREAD"` is one word); inside it `\"` and `\\`
/// are escapes and any other backslash stays as typed (so a regex keeps `\w`). `""` is an empty
/// word. Error: an unterminated quote, at the column of its opening `"`.
[[nodiscard]] std::expected<std::vector<Token>, ParseError> tokenize(std::string_view line);

}  // namespace gomo::cli
