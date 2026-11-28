#include "core/extension_file.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <utility>

#include "core/coord_notation.hpp"
#include "core/tokenizer.hpp"

namespace gomo::cli {

namespace {

using Fail = std::unexpected<std::string>;

bool isSpace(char c) noexcept { return c == ' ' || c == '\t'; }

// Cuts the line at a `#` that starts a word outside quotes; the quote rules match tokenize(), so
// a regex like "a #b" or "\"#\"" keeps its `#`.
std::string_view stripComment(std::string_view line) {
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            if (c == '\\' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\')) {
                ++i;
            } else if (c == '"') {
                quoted = false;
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == '#' && (i == 0 || isSpace(line[i - 1]))) {
            return line.substr(0, i);
        }
    }
    return line;
}

std::optional<std::int64_t> toInt(std::string_view text) noexcept {
    std::int64_t value = 0;
    auto [end, ec]     = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

std::optional<double> toDouble(std::string_view text) noexcept {
    // A digit is required so `inf` and `nan` are rejected, as by inferValue.
    if (!std::ranges::any_of(text, [](char c) { return c >= '0' && c <= '9'; })) return {};
    double value   = 0;
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

std::optional<bool> toBool(std::string_view text) noexcept {
    if (text == "true" || text == "1" || text == "yes" || text == "on") return true;
    if (text == "false" || text == "0" || text == "no" || text == "off") return false;
    return std::nullopt;
}

std::optional<ExtType> typeNamed(std::string_view name) noexcept {
    if (name == "int") return ExtType::Int;
    if (name == "double") return ExtType::Double;
    if (name == "bool") return ExtType::Bool;
    if (name == "coord") return ExtType::Coord;
    if (name == "coords") return ExtType::Coords;
    if (name == "string") return ExtType::String;
    return std::nullopt;
}

std::string_view typeName(ExtType type) noexcept {
    switch (type) {
    case ExtType::Int: return "int";
    case ExtType::Double: return "double";
    case ExtType::Bool: return "bool";
    case ExtType::Coord: return "coord";
    case ExtType::Coords: return "coords";
    case ExtType::String: return "string";
    }
    return "string";
}

// Splits `text` at `sep`; an empty text gives no parts.
std::vector<std::string_view> split(std::string_view text, char sep) {
    std::vector<std::string_view> parts;
    if (text.empty()) return parts;
    std::size_t start = 0;
    while (true) {
        const auto at = text.find(sep, start);
        parts.push_back(text.substr(start, at - start));
        if (at == std::string_view::npos) break;
        start = at + 1;
    }
    return parts;
}

// A CLI command name or a parse tag: a letter, then letters, digits, `-` or `_`.
bool isName(std::string_view text) noexcept {
    const auto word = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '-' || c == '_';
    };
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    return !text.empty() && letter(text.front()) && std::ranges::all_of(text, word);
}

bool hasControl(std::string_view text) noexcept {
    return std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) < 0x20; });
}

// `key=value` words after the name; each key once.
struct Options {
    std::vector<std::pair<std::string, Token>> items;

    [[nodiscard]] const Token* get(std::string_view key) const {
        for (const auto& [k, v] : items) {
            if (k == key) return &v;
        }
        return nullptr;
    }
};

std::expected<Options, std::string> keyValues(std::span<const Token>            words,
                                              std::span<const std::string_view> keys) {
    Options options;
    for (const Token& word : words) {
        const auto eq = word.text.find('=');
        if (eq == std::string::npos || eq == 0) {
            return Fail("expected key=value, got '" + word.text + "'");
        }
        std::string key = word.text.substr(0, eq);
        if (!std::ranges::contains(keys, std::string_view{key})) {
            std::string known;
            for (std::string_view k : keys) known += (known.empty() ? "" : ", ") + std::string(k);
            return Fail("unknown key '" + key + "' (" + known + ")");
        }
        if (options.get(key)) return Fail("'" + key + "' given twice");
        Token value{word.text.substr(eq + 1), word.column + static_cast<int>(eq) + 1, word.quoted};
        options.items.emplace_back(std::move(key), std::move(value));
    }
    return options;
}

std::expected<ExtUntil, std::string> parseUntil(std::string_view text) {
    ExtUntil until;
    for (std::string_view part : split(text, '|')) {
        if (part == "terminal") {
            until.terminal = true;
        } else if (part == "error") {
            until.error = true;
        } else if (part.starts_with("custom:") && part.size() > 7) {
            until.customTags.emplace_back(part.substr(7));
        } else if (part.starts_with("token:") && part.size() > 6) {
            until.tokens.emplace_back(part.substr(6));
        } else {
            return Fail("bad until '" + std::string(part) +
                        "' (none, terminal, error, custom:<tag>, token:<text>, joined by |)");
        }
    }
    if (!until.terminal && !until.error && until.customTags.empty() && until.tokens.empty()) {
        return Fail("empty until");
    }
    return until;
}

constexpr std::string_view kCommandKeys[] = {"name",       "args",  "setup", "block",
                                             "terminator", "until", "force"};

std::expected<ExtCommandDef, std::string> parseCommandLine(std::span<const Token> words,
                                                           const Extensions&      known) {
    if (words.empty() || words[0].text.find('=') != std::string::npos) {
        return Fail("missing command name (command <name> name=<engine command> ...)");
    }
    ExtCommandDef def;
    def.name = words[0].text;
    if (!isName(def.name)) {
        return Fail("bad command name '" + def.name + "' (a letter, then letters, digits, - or _)");
    }
    if (std::ranges::contains(commandNames(), std::string_view{def.name})) {
        return Fail("'" + def.name + "' is a built-in command");
    }
    if (known.find(def.name)) return Fail("command '" + def.name + "' already defined");
    auto options = keyValues(words.subspan(1), kCommandKeys);
    if (!options) return std::unexpected(options.error());

    const Token* name = options->get("name");
    if (!name || name->text.find_first_not_of(' ') == std::string::npos) {
        return Fail("missing name=<engine command>");
    }
    if (hasControl(name->text)) return Fail("name holds a control character");
    def.head = name->text;
    if (const Token* args = options->get("args")) {
        const auto parts = split(args->text, ',');
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const auto type = typeNamed(parts[i]);
            if (!type) {
                return Fail("unknown argument type '" + std::string(parts[i]) +
                            "' (int, double, bool, coord, coords, string)");
            }
            if (*type == ExtType::Coords && i + 1 != parts.size()) {
                return Fail("'coords' must be the last argument type");
            }
            def.args.push_back(*type);
        }
    }
    for (const auto& [key, flag] :
         {std::pair{"setup", &def.setupPosition}, std::pair{"block", &def.blockPosition}}) {
        const Token* value = options->get(key);
        if (!value) continue;
        if (value->text != "position") {
            return Fail(std::string(key) + " must be 'position', got '" + value->text + "'");
        }
        *flag = true;
    }
    if (const Token* terminator = options->get("terminator")) {
        if (terminator->text.empty() || hasControl(terminator->text)) {
            return Fail("bad terminator '" + terminator->text + "'");
        }
        def.terminator = terminator->text;
    }
    if (const Token* until = options->get("until"); until && until->text != "none") {
        auto parsed = parseUntil(until->text);
        if (!parsed) return std::unexpected(parsed.error());
        def.until = std::move(*parsed);
    }
    if (const Token* force = options->get("force")) {
        const auto value = toBool(force->text);
        if (!value) return Fail("force must be yes or no, got '" + force->text + "'");
        def.force = *value;
    }
    return def;
}

constexpr std::string_view kParseKeys[] = {"regex", "fields"};

std::expected<ExtParseRule, std::string> parseRuleLine(std::span<const Token> words,
                                                       const Extensions&      known) {
    if (words.empty() || words[0].text.find('=') != std::string::npos) {
        return Fail("missing rule name (parse <name> regex=\"...\" fields=...)");
    }
    ExtParseRule rule;
    rule.tag = words[0].text;
    if (!isName(rule.tag)) {
        return Fail("bad parse rule name '" + rule.tag +
                    "' (a letter, then letters, digits, - or _)");
    }
    // The ABOUT reply is CustomEvent "about": identify() and the stop nudge depend on it.
    if (rule.tag == "about") return Fail("'about' is reserved for the engine identification");
    const bool taken = std::ranges::any_of(
        known.parseRules, [&](const ExtParseRule& r) { return r.tag == rule.tag; });
    if (taken) return Fail("parse rule '" + rule.tag + "' already defined");
    auto options = keyValues(words.subspan(1), kParseKeys);
    if (!options) return std::unexpected(options.error());
    const Token* regex = options->get("regex");
    if (!regex || regex->text.empty()) return Fail("missing regex=\"...\"");
    rule.pattern = regex->text;
    if (const Token* fields = options->get("fields")) {
        for (std::string_view part : split(fields->text, ',')) {
            const auto colon = part.find(':');
            const auto type =
                colon == std::string_view::npos ? std::nullopt : typeNamed(part.substr(colon + 1));
            if (colon == 0 || !type || *type == ExtType::Coords) {
                return Fail("bad field '" + std::string(part) +
                            "' (name:type, type int, double, bool, coord or string)");
            }
            rule.fields.push_back(ExtField{std::string(part.substr(0, colon)), *type});
        }
    }
    try {
        rule.regex = std::make_shared<const std::regex>(rule.pattern, std::regex::ECMAScript);
    } catch (const std::regex_error& e) { return Fail("bad regex: " + std::string(e.what())); }
    if (rule.regex->mark_count() != rule.fields.size()) {
        return Fail("regex has " + std::to_string(rule.regex->mark_count()) +
                    " capture groups but " + std::to_string(rule.fields.size()) + " fields");
    }
    return rule;
}

std::expected<std::vector<ExtEntry>, std::string> parseEntries(ExtTarget              target,
                                                               std::span<const Token> words) {
    if (words.empty()) return Fail("missing key=value");
    std::vector<ExtEntry> entries;
    for (const Token& word : words) {
        const auto eq = word.text.find('=');
        if (eq == std::string::npos || eq == 0) {
            return Fail("expected key=value, got '" + word.text + "'");
        }
        std::string key = word.text.substr(0, eq);
        if (std::ranges::any_of(key, [](char c) { return isSpace(c); }) || hasControl(key)) {
            return Fail("bad key '" + key + "'");
        }
        const Token value{word.text.substr(eq + 1), word.column + static_cast<int>(eq) + 1,
                          word.quoted};
        if (value.text.empty() && !value.quoted) return Fail("missing value for " + key);
        entries.push_back(ExtEntry{target, std::move(key), inferValue(value), {}});
    }
    return entries;
}

}  // namespace

std::string ExtError::message() const {
    return source.file + ":" + std::to_string(source.line) + ": " + text;
}

std::vector<std::string> Extensions::commandNames() const {
    std::vector<std::string> names;
    for (const auto& def : commands) names.push_back(def.name);
    return names;
}

const ExtCommandDef* Extensions::find(std::string_view name) const {
    for (const auto& def : commands) {
        if (def.name == name) return &def;
    }
    return nullptr;
}

std::vector<ExtError> parseExtensionFile(std::string_view file, std::string_view text,
                                         Extensions& into) {
    std::vector<ExtError> errors;
    int                   number = 0;
    std::size_t           start  = 0;
    while (start <= text.size()) {
        const auto end  = text.find('\n', start);
        auto       line = text.substr(start, end == std::string_view::npos ? end : end - start);
        start           = end == std::string_view::npos ? text.size() + 1 : end + 1;
        ++number;
        if (line.ends_with('\r')) line.remove_suffix(1);
        const ExtSource source{std::string(file), number};
        const auto      fail = [&](std::string message) {
            errors.push_back(ExtError{source, std::move(message)});
        };
        auto words = tokenize(stripComment(line));
        if (!words) {
            fail(words.error().text + " (column " + std::to_string(words.error().column) + ")");
            continue;
        }
        if (words->empty()) continue;
        const Token&                 head = (*words)[0];
        const std::span<const Token> rest = std::span<const Token>(*words).subspan(1);
        if (head.quoted) {
            fail("unknown definition '" + head.text + "' (command, parse, rule, layout)");
        } else if (head.text == "command") {
            auto def = parseCommandLine(rest, into);
            if (!def) {
                fail(def.error());
                continue;
            }
            def->source = source;
            into.commands.push_back(std::move(*def));
        } else if (head.text == "parse") {
            auto rule = parseRuleLine(rest, into);
            if (!rule) {
                fail(rule.error());
                continue;
            }
            rule->source = source;
            into.parseRules.push_back(std::move(*rule));
        } else if (head.text == "rule" || head.text == "layout") {
            auto entries =
                parseEntries(head.text == "rule" ? ExtTarget::Rule : ExtTarget::Layout, rest);
            if (!entries) {
                fail(entries.error());
                continue;
            }
            for (auto& entry : *entries) {
                entry.source = source;
                into.entries.push_back(std::move(entry));
            }
        } else {
            fail("unknown definition '" + head.text + "' (command, parse, rule, layout)");
        }
    }
    return errors;
}

std::optional<Value> fieldValue(ExtType type, std::string_view text) {
    switch (type) {
    case ExtType::Int:
        if (auto v = toInt(text)) return Value{*v};
        return std::nullopt;
    case ExtType::Double:
        if (auto v = toDouble(text)) return Value{*v};
        return std::nullopt;
    case ExtType::Bool:
        if (auto v = toBool(text)) return Value{*v};
        return std::nullopt;
    case ExtType::Coord: {
        const auto spec = parseCoordSpec(text);
        if (!spec || spec->form != CoordSpec::Form::Xy) return std::nullopt;
        return Value{Coord{spec->column, spec->row}};
    }
    case ExtType::Coords: return std::nullopt;
    case ExtType::String: return Value{std::string(text)};
    }
    return std::nullopt;
}

std::expected<std::vector<Value>, std::string> commandArgs(const ExtCommandDef&         def,
                                                           std::span<const std::string> args,
                                                           int boardWidth, int boardHeight) {
    const bool        many  = !def.args.empty() && def.args.back() == ExtType::Coords;
    const std::size_t fixed = def.args.size();
    if (many ? args.size() < fixed : args.size() != fixed) {
        std::string types;
        for (ExtType t : def.args) types += " <" + std::string(typeName(t)) + ">";
        return Fail(def.name + ": expected " + (many ? "at least " : "") + std::to_string(fixed) +
                    " argument" + (fixed == 1 ? "" : "s") + " (" + def.name + types + ")");
    }
    const auto cell = [&](const std::string& text) -> std::expected<Coord, std::string> {
        auto c = parseCoord(text, boardHeight);
        if (!c) return Fail(def.name + ": " + c.error());
        if (c->x < 0 || c->y < 0 || c->x >= boardWidth || c->y >= boardHeight) {
            return Fail(def.name + ": " + text + " is off the board");
        }
        return *c;
    };
    std::vector<Value> values;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const ExtType type = def.args[std::min(i, fixed - 1)];
        if (type == ExtType::Coords) {
            std::vector<Coord> cells;
            for (; i < args.size(); ++i) {
                auto c = cell(args[i]);
                if (!c) return std::unexpected(c.error());
                cells.push_back(*c);
            }
            values.emplace_back(std::move(cells));
            break;
        }
        if (type == ExtType::Coord) {
            auto c = cell(args[i]);
            if (!c) return std::unexpected(c.error());
            values.emplace_back(*c);
            continue;
        }
        auto value = fieldValue(type, args[i]);
        if (!value) {
            return Fail(def.name + ": argument " + std::to_string(i + 1) + " must be " +
                        std::string(typeName(type)) + ", got '" + args[i] + "'");
        }
        values.push_back(std::move(*value));
    }
    return values;
}

}  // namespace gomo::cli
