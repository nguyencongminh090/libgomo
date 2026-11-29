#include "core/cli_args.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>

#include "gomo/core/position.hpp"

namespace gomo::cli {

namespace {

std::unexpected<ArgsError> fail(std::string text) {
    return std::unexpected(ArgsError{std::move(text)});
}

std::optional<std::int64_t> parseNonNegative(std::string_view text) noexcept {
    std::int64_t value = 0;
    auto [end, ec]     = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || ec != std::errc{} || end != text.data() + text.size() || value < 0) {
        return std::nullopt;
    }
    return value;
}

std::expected<BoardSize, ArgsError> parseBoard(std::string_view text) {
    const auto x    = text.find_first_of("xX");
    const auto side = [&](std::string_view part) -> std::optional<int> {
        const auto value = parseNonNegative(part);
        if (!value || *value < 1 || *value > Position::kMaxSide) return std::nullopt;
        return static_cast<int>(*value);
    };
    const auto width  = x == std::string_view::npos ? std::nullopt : side(text.substr(0, x));
    const auto height = x == std::string_view::npos ? std::nullopt : side(text.substr(x + 1));
    if (!width || !height) {
        return fail("--board: expected WxH with sides 1.." + std::to_string(Position::kMaxSide) +
                    ", got '" + std::string(text) + "'");
    }
    return BoardSize{*width, *height};
}

std::expected<std::chrono::milliseconds, ArgsError> parseMs(std::string_view flag,
                                                            std::string_view text) {
    const auto value = parseNonNegative(text);
    if (!value) {
        return fail(std::string(flag) + ": expected milliseconds >= 0, got '" + std::string(text) +
                    "'");
    }
    return std::chrono::milliseconds{*value};
}

// Reuses the `rule` command grammar so the flag and the command never drift apart.
std::expected<Rules, ArgsError> parseRules(std::string_view text) {
    const auto action = parseCommand("rule " + std::string(text));
    if (!action) return fail("--rule: " + action.error().text);
    const auto& set = std::get<SetRule>(*action);
    Rules       rules;
    rules.board    = set.board;
    rules.opening  = set.opening.value_or(OpeningRule::FreeOpen);
    rules.maxMoves = set.maxMoves;
    return rules;
}

std::expected<Protocol, ArgsError> parseProtocol(std::string_view text) {
    if (text == "gomocup") return Protocol::Gomocup;
    if (text == "gtp") return Protocol::Gtp;
    if (text == "katagomo") return Protocol::KataGomo;
    return fail("--protocol: expected gomocup, gtp, or katagomo, got '" + std::string(text) + "'");
}

}  // namespace

std::expected<Config, ArgsError> parseArgs(std::span<const std::string_view> args) {
    Config                        config;
    std::vector<std::string_view> seen;
    bool                          cwdGiven = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view word = args[i];
        if (!word.starts_with("--")) return fail("unexpected argument '" + std::string(word) + "'");
        const auto             eq   = word.find('=');
        const std::string_view flag = word.substr(0, eq);
        const std::string      name(flag);
        const auto             value = [&]() -> std::expected<std::string_view, ArgsError> {
            if (eq != std::string_view::npos) return word.substr(eq + 1);
            if (i + 1 == args.size()) return fail(name + ": missing value");
            return args[++i];
        };
        if (flag == "--stderr" || flag == "--ascii" || flag == "--help" || flag == "--version") {
            if (eq != std::string_view::npos) return fail(name + ": takes no value");
            if (flag == "--stderr") config.mergeStderr = true;
            if (flag == "--ascii") config.ascii = true;
            if (flag == "--help") config.showHelp = true;
            if (flag == "--version") config.showVersion = true;
            continue;
        }
        if (flag == "--arg" || flag == "--ext") {
            const auto v = value();
            if (!v) return std::unexpected(v.error());
            (flag == "--arg" ? config.args : config.extFiles).emplace_back(*v);
            continue;
        }
        if (flag != "--engine" && flag != "--protocol" && flag != "--cwd" && flag != "--board" &&
            flag != "--rule" && flag != "--time" && flag != "--grace") {
            return fail("unknown flag '" + name + "'");
        }
        if (std::ranges::contains(seen, flag)) return fail(name + ": given twice");
        seen.push_back(flag);
        const auto v = value();
        if (!v) return std::unexpected(v.error());
        if (flag == "--engine") {
            if (v->empty()) return fail("--engine: empty path");
            config.program = *v;
        } else if (flag == "--protocol") {
            const auto proto = parseProtocol(*v);
            if (!proto) return std::unexpected(proto.error());
            config.protocol = *proto;
        } else if (flag == "--cwd") {
            config.workingDirectory = *v;
            cwdGiven                = true;
        } else if (flag == "--board") {
            const auto board = parseBoard(*v);
            if (!board) return std::unexpected(board.error());
            config.board = *board;
        } else if (flag == "--rule") {
            const auto rules = parseRules(*v);
            if (!rules) return std::unexpected(rules.error());
            config.rules = *rules;
        } else {
            const auto ms = parseMs(name, *v);
            if (!ms) return std::unexpected(ms.error());
            // `--time 0` means no limit, as `go time=0` does (owner answer 2026-11-28).
            if (flag == "--time") {
                config.turnTime = ms->count() == 0 ? std::nullopt : std::optional{*ms};
            } else {
                config.grace = *ms;
            }
        }
    }
    if (config.showHelp || config.showVersion) return config;
    if (config.program.empty()) return fail("--engine is required");
    // Owner answer 2026-11-28: the engine runs in its own directory unless --cwd says otherwise.
    if (!cwdGiven) {
        const auto slash = config.program.rfind('/');
        if (slash != std::string::npos) config.workingDirectory = config.program.substr(0, slash);
        if (slash == 0) config.workingDirectory = "/";
    }
    return config;
}

std::string_view usage() noexcept {
    return "usage: gomo-cli --engine <path> [--protocol gomocup|gtp|katagomo] [--arg <word>]...\n"
           "                [--cwd <dir>] [--stderr] [--ascii] [--board WxH]\n"
           "                [--rule \"<freestyle|standard|renju> [opening ...] [maxmoves N]\"]\n"
           "                [--time <ms>] [--grace <ms>] [--ext <file>]...\n"
           "       gomo-cli --help | --version\n";
}

}  // namespace gomo::cli
