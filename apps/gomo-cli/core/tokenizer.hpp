// Command-line words for gomo-cli (app core layer): the library's quoting tokenizer
// (gomo/profile/tokenizer.hpp, EP-03) under the names the command parser uses.
#pragma once

#include "gomo/profile/tokenizer.hpp"

namespace gomo::cli {

/// A rejected command line: where it went wrong and why. Shown inline under the command line.
using ParseError = profile::ColumnError;
/// One word of a command line.
using Token = profile::Token;
using profile::tokenize;

}  // namespace gomo::cli
