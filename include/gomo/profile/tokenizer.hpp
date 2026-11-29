// Quoting word splitter (profile layer, design EP-08): the one tokenizer shared by the profile
// loader and by products that read command lines in the same syntax. Pure, no I/O.
#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace gomo::profile {

/// A rejected line: the column where it went wrong and why.
struct ColumnError {
    int         column{};  ///< 1-based byte column in the line; one past the end when missing.
    std::string text{};    ///< Short message for the user.

    /// Compares column and text.
    bool operator==(const ColumnError&) const = default;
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
/// word. Error: an unterminated quote, at the column of its opening `"`. Pure; never throws
/// except std::bad_alloc.
[[nodiscard]] std::expected<std::vector<Token>, ColumnError> tokenize(std::string_view line);

}  // namespace gomo::profile
