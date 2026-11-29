// Startup flags of gomo-cli (app core layer): argv -> Config, pure (planning gomo-cli, F7).
// The engine fields mirror ProcessOptions as plain data, because the core may not include
// gomo/process; the wiring copies them over.
#pragma once

#include <chrono>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "gomo/core/rules.hpp"

namespace gomo::cli {

/// Engine protocol selected at startup (`--protocol`).
enum class Protocol {
    Gomocup,   ///< Standard Gomocup / Rapfi protocol (default).
    Gtp,       ///< Go Text Protocol with KataGomo Gomoku extensions.
    KataGomo,  ///< KataGomo `gom` mode protocol.
};

/// Everything the startup flags decide.
struct Config {
    std::string              program{};  ///< `--engine`: the engine binary (ProcessOptions).
    Protocol                 protocol{Protocol::Gomocup};  ///< `--protocol`: engine protocol.
    std::vector<std::string> args{};  ///< `--arg`, repeatable, in order (ProcessOptions).
    /// `--cwd`; when not given, the directory part of `program`, or empty (inherit) when
    /// `program` has no `/` and is looked up in PATH (ProcessOptions::workingDirectory).
    std::string workingDirectory{};
    bool        mergeStderr{false};  ///< `--stderr`: keep the engine's stderr in the log.
    bool        ascii{false};        ///< `--ascii`: use ASCII board glyphs instead of Unicode.
    BoardSize   board{};             ///< `--board WxH`, default 15x15.
    Rules       rules{};             ///< `--rule`, same words as the `rule` command.
    /// `--time` in ms per move, default 5000. `--time 0` empties it: no limit.
    std::optional<std::chrono::milliseconds> turnTime{std::chrono::milliseconds{5000}};
    /// `--grace` in ms for DeadlineEngine::Options; empty keeps the library default.
    std::optional<std::chrono::milliseconds> grace{};
    std::vector<std::string>                 extFiles{};  ///< `--ext`, repeatable, in order.
    std::optional<std::string> loadFile{};    ///< `--load`: replay game script at start.
    bool                       batch{false};  ///< `--batch`: headless mode reading stdin.
    std::optional<std::string> scriptFile{};  ///< `--script`: headless mode reading file.
    bool                       json{false};   ///< `--json`: JSONL output in batch mode.
    bool showHelp{false};     ///< `--help` / `-h`: print usage(); `--engine` is then not required.
    bool showVersion{false};  ///< `--version` / `-v`: print version; `--engine` is not required.
};

/// Why the startup flags were rejected.
struct ArgsError {
    std::string text{};  ///< One line naming the flag and the problem.
};

/// Parses the flags after the program name. Each flag takes its value as the next word or as
/// `--flag=value`; the value of `--arg` may itself start with `-`. Errors: unknown flag, missing
/// or bad value, a single-valued flag given twice, a positional word, or no `--engine`.
[[nodiscard]] std::expected<Config, ArgsError> parseArgs(std::span<const std::string_view> args);

/// Returns the usage text printed for `--help` and after an ArgsError.
[[nodiscard]] std::string_view usage() noexcept;

}  // namespace gomo::cli
