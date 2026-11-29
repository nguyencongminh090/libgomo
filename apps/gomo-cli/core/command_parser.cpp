#include "core/command_parser.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <limits>

#include "gomo/core/position.hpp"

namespace gomo::cli {

namespace {

using Result = std::expected<Action, ParseError>;
using Args   = std::span<const Token>;

constexpr std::array<std::string_view, 17> kNames{
    "analyze", "cmd",  "engine", "ext",  "go",   "help", "layout", "load", "new",
    "play",    "quit", "raw",    "redo", "rule", "save", "stop",   "undo"};

std::unexpected<ParseError> fail(int column, std::string text) {
    return std::unexpected(ParseError{column, std::move(text)});
}

std::unexpected<ParseError> unexpectedWord(const Token& token) {
    return fail(token.column, "unexpected '" + token.text + "'");
}

// A keyword is matched only when unquoted, so `"best"` can never mean `play best`.
bool is(const Token& token, std::string_view word) noexcept {
    return !token.quoted && token.text == word;
}

// Whole-text integer; from_chars rejects '+', spaces and overflow.
std::optional<std::int64_t> parseInteger(std::string_view text) noexcept {
    std::int64_t value = 0;
    auto [end, ec]     = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

// Checks the argument count: `args` must hold between `min` and `max` words.
std::optional<ParseError> arity(Args args, std::size_t min, std::size_t max, int end,
                                std::string_view missing) {
    if (args.size() < min) return ParseError{end, "missing " + std::string(missing)};
    if (args.size() > max)
        return ParseError{args[max].column, "unexpected '" + args[max].text + "'"};
    return std::nullopt;
}

std::expected<CoordSpec, ParseError> coordAt(const Token& token) {
    return parseCoordSpec(token.text).transform_error([&](std::string text) {
        return ParseError{token.column, std::move(text)};
    });
}

std::expected<int, ParseError> boardSide(const Token& token) {
    const auto value = parseInteger(token.text);
    if (!value || *value < 1 || *value > Position::kMaxSide) {
        return fail(token.column, "board side must be 1.." + std::to_string(Position::kMaxSide) +
                                      ", got '" + token.text + "'");
    }
    return static_cast<int>(*value);
}

Result parseAnalyze(Args args, int end) {
    if (args.empty()) return fail(end, "missing coordinate (analyze h8 [i9 ...])");
    Analyze analyze;
    for (const Token& token : args) {
        auto at = coordAt(token);
        if (!at) return std::unexpected(at.error());
        analyze.cells.push_back(*at);
    }
    return analyze;
}

Result parsePlay(Args args, int end) {
    if (auto e = arity(args, 1, 1, end, "coordinate (h8, x,y or best)")) return std::unexpected(*e);
    if (is(args[0], "best")) return PlayBest{};
    return coordAt(args[0]).transform([](CoordSpec at) -> Action { return Play{at}; });
}

Result parseNew(Args args, int end) {
    if (args.empty()) return NewGame{};
    if (auto e = arity(args, 2, 2, end, "board height")) return std::unexpected(*e);
    const auto width = boardSide(args[0]);
    if (!width) return std::unexpected(width.error());
    const auto height = boardSide(args[1]);
    if (!height) return std::unexpected(height.error());
    return NewGame{BoardSize{*width, *height}};
}

Result parseGo(Args args) {
    Go                       go;
    std::vector<std::string> seen;
    for (const Token& token : args) {
        const auto eq = token.text.find('=');
        if (eq == std::string::npos) {
            return fail(token.column, "expected key=value, got '" + token.text + "'");
        }
        const std::string      key         = token.text.substr(0, eq);
        const std::string_view value       = std::string_view(token.text).substr(eq + 1);
        const int              valueColumn = token.column + static_cast<int>(eq) + 1;
        if (key != "time" && key != "depth" && key != "nodes" && key != "match") {
            return fail(token.column,
                        "unknown go option '" + key + "' (time, depth, nodes, match)");
        }
        if (std::ranges::contains(seen, key))
            return fail(token.column, "'" + key + "' given twice");
        seen.push_back(key);
        const auto number = parseInteger(value);
        const bool isTime = key == "time" || key == "match";
        if (!number || *number < (isTime ? 0 : 1) ||
            (key == "depth" && *number > std::numeric_limits<int>::max())) {
            return fail(
                valueColumn,
                key + (isTime ? " must be milliseconds >= 0" : " must be a positive integer") +
                    ", got '" + std::string(value) + "'");
        }
        // Owner answer 2026-11-28: time=0 means no limit (empty field), never 0 ms.
        const std::optional<std::chrono::milliseconds> ms =
            *number == 0 ? std::nullopt : std::optional{std::chrono::milliseconds{*number}};
        if (key == "time") {
            go.limits.turnTime = ms;
            go.timeGiven       = true;
        } else if (key == "match") {
            go.limits.matchTime = ms;
        } else if (key == "depth") {
            go.limits.maxDepth = static_cast<int>(*number);
        } else {
            go.limits.maxNodes = *number;
        }
    }
    return go;
}

Result parseRule(Args args, int end) {
    if (args.empty()) return fail(end, "missing board rule (freestyle, standard, renju)");
    SetRule rule;
    if (is(args[0], "freestyle")) {
        rule.board = BoardRule::Freestyle;
    } else if (is(args[0], "standard")) {
        rule.board = BoardRule::Standard;
    } else if (is(args[0], "renju")) {
        rule.board = BoardRule::Renju;
    } else {
        return fail(args[0].column,
                    "unknown board rule '" + args[0].text + "' (freestyle, standard, renju)");
    }
    for (std::size_t i = 1; i < args.size(); i += 2) {
        const Token& option = args[i];
        if (!is(option, "opening") && !is(option, "maxmoves")) {
            return fail(option.column,
                        "unknown rule option '" + option.text + "' (opening, maxmoves)");
        }
        if (i + 1 == args.size()) return fail(end, "missing value for " + option.text);
        const Token& value = args[i + 1];
        if (is(option, "opening")) {
            if (rule.opening) return fail(option.column, "'opening' given twice");
            if (is(value, "free")) {
                rule.opening = OpeningRule::FreeOpen;
            } else if (is(value, "swap1")) {
                rule.opening = OpeningRule::Swap1;
            } else if (is(value, "swap2")) {
                rule.opening = OpeningRule::Swap2;
            } else {
                return fail(value.column,
                            "unknown opening '" + value.text + "' (free, swap1, swap2)");
            }
            continue;
        }
        if (rule.maxMoves) return fail(option.column, "'maxmoves' given twice");
        const auto number = parseInteger(value.text);
        Rules      check;
        if (number && *number >= std::numeric_limits<int>::min() &&
            *number <= std::numeric_limits<int>::max()) {
            check.maxMoves = static_cast<int>(*number);
        }
        // The library's validate() owns the rule; the parser only maps its error to a column.
        if (!check.maxMoves || !validate(check)) {
            return fail(value.column,
                        "maxmoves must be a positive integer, got '" + value.text + "'");
        }
        rule.maxMoves = check.maxMoves;
    }
    return rule;
}

Result parseLayout(Args args, int end) {
    if (args.empty()) return fail(end, "missing layout change (block, torus, portal)");
    const Args rest = args.subspan(1);
    if (is(args[0], "block")) {
        if (auto e = arity(rest, 1, 1, end, "coordinate")) return std::unexpected(*e);
        return coordAt(rest[0]).transform([](CoordSpec at) -> Action { return LayoutBlock{at}; });
    }
    if (is(args[0], "torus")) {
        if (auto e = arity(rest, 1, 1, end, "on or off")) return std::unexpected(*e);
        if (is(rest[0], "on")) return LayoutTorus{true};
        if (is(rest[0], "off")) return LayoutTorus{false};
        return fail(rest[0].column, "expected on or off, got '" + rest[0].text + "'");
    }
    if (is(args[0], "portal")) {
        if (auto e = arity(rest, 2, 2, end, "portal cell")) return std::unexpected(*e);
        const auto a = coordAt(rest[0]);
        if (!a) return std::unexpected(a.error());
        const auto b = coordAt(rest[1]);
        if (!b) return std::unexpected(b.error());
        return LayoutPortal{*a, *b};
    }
    return fail(args[0].column,
                "unknown layout change '" + args[0].text + "' (block, torus, portal)");
}

Result parseCmd(Args args, int end) {
    if (args.empty() || (!args[0].quoted && args[0].text.starts_with("--"))) {
        return fail(args.empty() ? end : args[0].column, "missing engine command name");
    }
    Cmd cmd{.name = args[0].text, .args = {}, .until = {}, .force = false};
    // Options may stand anywhere after the name; a quoted "--force" is a plain argument.
    for (std::size_t i = 1; i < args.size(); ++i) {
        const Token& token = args[i];
        if (is(token, "--force")) {
            if (cmd.force) return fail(token.column, "'--force' given twice");
            cmd.force = true;
        } else if (is(token, "--until")) {
            if (cmd.until) return fail(token.column, "'--until' given twice");
            if (i + 1 == args.size()) return fail(end, "missing token after --until");
            cmd.until = args[++i].text;
        } else if (!token.quoted && token.text.starts_with("--")) {
            return fail(token.column, "unknown option '" + token.text + "' (--until, --force)");
        } else {
            cmd.args.push_back(token.text);
        }
    }
    return cmd;
}

Result parseExt(Args args, int end) {
    if (args.empty()) return fail(end, "missing ext change (rule, layout, clear)");
    if (is(args[0], "clear")) {
        if (auto e = arity(args.subspan(1), 0, 0, end, "")) return std::unexpected(*e);
        return ExtClear{};
    }
    ExtTarget target{};
    if (is(args[0], "rule")) {
        target = ExtTarget::Rule;
    } else if (is(args[0], "layout")) {
        target = ExtTarget::Layout;
    } else {
        return fail(args[0].column,
                    "unknown ext change '" + args[0].text + "' (rule, layout, clear)");
    }
    const Args rest = args.subspan(1);
    if (auto e = arity(rest, 1, 2, end, "extension key")) return std::unexpected(*e);
    if (rest.size() == 1) return fail(end, "missing value for " + rest[0].text);
    if (rest[0].text.empty()) return fail(rest[0].column, "empty extension key");
    return ExtSet{target, rest[0].text, inferValue(rest[1])};
}

Result parseExtCall(const Token& head, Args args) {
    ExtCall call{.name = head.text, .args = {}, .force = false};
    for (const Token& token : args) {
        if (is(token, "--force")) {
            if (call.force) return fail(token.column, "'--force' given twice");
            call.force = true;
        } else if (!token.quoted && token.text.starts_with("--")) {
            return fail(token.column, "unknown option '" + token.text + "' (--force)");
        } else {
            call.args.push_back(token.text);
        }
    }
    return call;
}

std::string_view resolveAlias(std::string_view word) noexcept {
    if (word == "p") return "play";
    if (word == "n") return "new";
    if (word == "q") return "quit";
    if (word == "a") return "analyze";
    if (word == "u") return "undo";
    if (word == "r") return "redo";
    return word;
}

Result parseTokens(Args tokens, int end, std::span<const std::string> extensions) {
    const Token& head = tokens[0];
    const Args   args = tokens.subspan(1);
    const auto   bare = [&](Action action) -> Result {
        if (!args.empty()) return unexpectedWord(args[0]);
        return action;
    };
    if (head.quoted) return fail(head.column, "unknown command '" + head.text + "'");
    // Extension commands take precedence over short aliases (so an `--ext` command named `a` or
    // `p` still works), while canonical built-in names always win over extensions.
    const std::string_view rawName   = head.text;
    const bool             isBuiltin = std::ranges::contains(kNames, rawName);
    if (!isBuiltin && std::ranges::contains(extensions, head.text)) return parseExtCall(head, args);
    const std::string_view name = isBuiltin ? rawName : resolveAlias(rawName);
    if (name == "play") return parsePlay(args, end);
    if (name == "undo") return bare(Undo{});
    if (name == "redo") return bare(Redo{});
    if (name == "new") return parseNew(args, end);
    if (name == "go") return parseGo(args);
    if (name == "analyze") return parseAnalyze(args, end);
    if (name == "stop") return bare(Stop{});
    if (name == "rule") return parseRule(args, end);
    if (name == "layout") return parseLayout(args, end);
    if (name == "cmd") return parseCmd(args, end);
    if (name == "engine") {
        if (auto e = arity(args, 1, 1, end, "engine action (restart)")) return std::unexpected(*e);
        if (is(args[0], "restart")) return EngineRestart{};
        return fail(args[0].column, "unknown engine action '" + args[0].text + "' (restart)");
    }
    if (name == "save") {
        if (auto e = arity(args, 1, 1, end, "file name")) return std::unexpected(*e);
        return Save{args[0].text};
    }
    if (name == "load") {
        if (auto e = arity(args, 1, 1, end, "file name")) return std::unexpected(*e);
        return Load{args[0].text};
    }
    if (name == "quit") return bare(Quit{});
    if (name == "help") {
        if (args.empty()) return Help{};
        if (args.size() > 1) return unexpectedWord(args[1]);
        return Help{args[0].text};
    }
    if (name == "ext") return parseExt(args, end);
    // After every built-in name: the extension loader refuses a clash, this keeps it harmless.
    if (std::ranges::contains(extensions, head.text)) return parseExtCall(head, args);
    return fail(head.column, "unknown command '" + head.text + "'");
}

}  // namespace

std::expected<Action, ParseError> parseCommand(std::string_view             line,
                                               std::span<const std::string> extensions) {
    const int end = static_cast<int>(line.size()) + 1;
    // `raw` keeps the rest of the line verbatim, so it is cut before tokenizing: an engine line
    // may hold quotes the tokenizer would reject or strip.
    const auto first = line.find_first_not_of(" \t");
    if (first != std::string_view::npos) {
        const auto wordEnd = line.find_first_of(" \t", first);
        if (line.substr(first, wordEnd - first) == "raw") {
            const auto text = wordEnd == std::string_view::npos
                                  ? std::string_view::npos
                                  : line.find_first_not_of(" \t", wordEnd);
            if (text == std::string_view::npos) return fail(end, "missing engine line");
            return Raw{std::string(line.substr(text))};
        }
    }
    const auto tokens = tokenize(line);
    if (!tokens) return std::unexpected(tokens.error());
    if (tokens->empty()) return fail(1, "empty command");
    return parseTokens(*tokens, end, extensions);
}

Value inferValue(const Token& token) {
    const std::string& text = token.text;
    if (token.quoted) return text;
    if (text == "true") return true;
    if (text == "false") return false;
    if (const auto integer = parseInteger(text)) return *integer;
    // A digit is required so `inf`, `-nan` and the like stay strings (NaN would break ==).
    const bool numeric = std::ranges::any_of(text, [](char c) { return c >= '0' && c <= '9'; });
    double     real    = 0;
    auto [end, ec]     = std::from_chars(text.data(), text.data() + text.size(), real);
    if (numeric && ec == std::errc{} && end == text.data() + text.size()) return real;
    if (text.contains(',')) {
        if (const auto spec = parseCoordSpec(text)) return Coord{spec->column, spec->row};
    }
    return text;
}

std::span<const std::string_view> commandNames() noexcept { return kNames; }

bool isReservedCommandName(std::string_view name) noexcept {
    return std::ranges::contains(kNames, resolveAlias(name));
}

std::string_view commandHelp(std::string_view name) noexcept {
    const std::string_view canonical = resolveAlias(name);
    if (canonical == "play") return "play <coord|best> (alias: p) -- play a stone or the best move";
    if (canonical == "undo") return "undo (alias: u) -- take back the last move";
    if (canonical == "redo") return "redo (alias: r) -- replay the last undone move";
    if (canonical == "new") return "new [W H] (alias: n) -- start a new game on WxH board";
    if (canonical == "go") return "go [time=ms] [depth=n] [nodes=n] [match=ms] -- start search";
    if (canonical == "analyze")
        return "analyze <coord>... (alias: a) -- analyze specific candidate cells";
    if (canonical == "stop") return "stop -- stop the running search or command";
    if (canonical == "rule")
        return "rule <freestyle|standard|renju> [opening free|swap1|swap2] [maxmoves N]";
    if (canonical == "layout") return "layout block <c> | portal <a> <b> | torus on|off | clear";
    if (canonical == "cmd") return "cmd <line> [--force] [--until <tok>] -- send engine command";
    if (canonical == "raw") return "raw <line> -- send a verbatim line to the engine";
    if (canonical == "engine") return "engine restart -- restart the engine process";
    if (canonical == "save") return "save <file> -- save the current game script";
    if (canonical == "load") return "load <file> -- load a saved game script";
    if (canonical == "ext") return "ext rule|layout <key> <value> | clear -- set extension key";
    if (canonical == "help") return "help [command] -- show keybindings and command reference";
    if (canonical == "quit") return "quit (alias: q) -- exit gomo-cli";
    return {};
}

std::vector<std::string> completeCommandName(std::string_view             prefix,
                                             std::span<const std::string> extra) {
    std::vector<std::string> matches;
    for (std::string_view name : kNames) {
        if (name.starts_with(prefix)) matches.emplace_back(name);
    }
    for (const std::string& name : extra) {
        if (name.starts_with(prefix)) matches.push_back(name);
    }
    std::ranges::sort(matches);
    const auto dup = std::ranges::unique(matches);
    matches.erase(dup.begin(), dup.end());
    return matches;
}

std::vector<std::string> completeArgument(std::string_view                  command,
                                          std::span<const std::string_view> priorArgs,
                                          std::string_view                  prefix,
                                          std::span<const std::string>      extra) {
    std::vector<std::string_view> pool;
    const auto                    add = [&](std::initializer_list<std::string_view> items) {
        pool.insert(pool.end(), items.begin(), items.end());
    };
    if (command == "rule") {
        if (priorArgs.empty()) {
            add({"freestyle", "renju", "standard"});
        } else if (priorArgs.back() == "opening") {
            add({"free", "swap1", "swap2"});
        } else if (priorArgs.back() != "maxmoves") {
            add({"maxmoves", "opening"});
        }
    } else if (command == "layout") {
        if (priorArgs.empty()) {
            add({"block", "clear", "portal", "torus"});
        } else if (priorArgs.size() == 1 && priorArgs[0] == "torus") {
            add({"off", "on"});
        }
    } else if (command == "engine") {
        if (priorArgs.empty()) add({"restart"});
    } else if (command == "ext") {
        if (priorArgs.empty()) add({"layout", "rule"});
    } else if (command == "play") {
        if (priorArgs.empty()) add({"best"});
    } else if (command == "cmd" || std::ranges::contains(extra, command)) {
        add({"--force", "--until"});
    }

    std::vector<std::string> matches;
    for (std::string_view item : pool) {
        if (item.starts_with(prefix)) matches.emplace_back(item);
    }
    std::ranges::sort(matches);
    const auto dup = std::ranges::unique(matches);
    matches.erase(dup.begin(), dup.end());
    return matches;
}

}  // namespace gomo::cli
