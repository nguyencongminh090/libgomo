#include "gomo/profile/loader.hpp"

#include <algorithm>
#include <cmath>
#include <expected>
#include <limits>
#include <regex>
#include <span>
#include <utility>

#include "frame_pattern.hpp"
#include "gomo/core/position.hpp"
#include "gomo/core/token.hpp"

namespace gomo::profile {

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

std::optional<bool> toBool(std::string_view text) noexcept {
    if (text == "true" || text == "1" || text == "yes" || text == "on") return true;
    if (text == "false" || text == "0" || text == "no" || text == "off") return false;
    return std::nullopt;
}

std::optional<ArgType> typeNamed(std::string_view name) noexcept {
    if (name == "int") return ArgType::Int;
    if (name == "double") return ArgType::Double;
    if (name == "bool") return ArgType::Bool;
    if (name == "coord") return ArgType::Coord;
    if (name == "coords") return ArgType::Coords;
    if (name == "string") return ArgType::String;
    if (name == "score") return ArgType::Score;
    return std::nullopt;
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

// A command, parse rule or frame name, or a map tag: a letter, then letters, digits, `-` or `_`.
bool isName(std::string_view text) noexcept {
    const auto word = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '-' || c == '_';
    };
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    return !text.empty() && letter(text.front()) && std::ranges::all_of(text, word);
}

// Tests below 0x20 only: the head and terminator messages are pinned (EP-03); `doc` also
// rejects DEL, as checkCommandDef does.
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

std::expected<Until, std::string> parseUntil(std::string_view text) {
    Until until;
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

// Runs a product hook; empty hook or no objection gives nothing.
std::optional<std::string> objection(
    const std::function<std::optional<std::string>(std::string_view)>& hook,
    std::string_view                                                   name) {
    return hook ? hook(name) : std::nullopt;
}

constexpr std::string_view kCommandKeys[] = {"name",       "args",  "setup", "block",
                                             "terminator", "until", "force"};

// The error order (name syntax, product hook, duplicate, keys) is the extension syntax's: which
// message a line with several faults gets is pinned by existing tests (EP-03 oracle).
std::expected<CommandDef, std::string> parseCommandLine(std::span<const Token> words,
                                                        const Profile&         known,
                                                        const LoadChecks&      checks) {
    if (words.empty() || words[0].text.find('=') != std::string::npos) {
        return Fail("missing command name (command <name> name=<engine command> ...)");
    }
    CommandDef def;
    def.name = words[0].text;
    if (!isName(def.name)) {
        return Fail("bad command name '" + def.name + "' (a letter, then letters, digits, - or _)");
    }
    if (auto why = objection(checks.commandName, def.name)) return Fail(std::move(*why));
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
            if (*type == ArgType::Coords && i + 1 != parts.size()) {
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
    if (auto valid = checkCommandDef(def); !valid) return Fail(valid.error());
    return def;
}

constexpr std::string_view kParseKeys[] = {"regex", "fields"};

std::expected<ShapeDef, std::string> parseRuleLine(std::span<const Token> words,
                                                   const Profile& known, const LoadChecks& checks) {
    if (words.empty() || words[0].text.find('=') != std::string::npos) {
        return Fail("missing rule name (parse <name> regex=\"...\" fields=...)");
    }
    ShapeDef shape;
    shape.name = words[0].text;
    if (!isName(shape.name)) {
        return Fail("bad parse rule name '" + shape.name +
                    "' (a letter, then letters, digits, - or _)");
    }
    if (auto why = objection(checks.shapeName, shape.name)) return Fail(std::move(*why));
    if (known.findShape(shape.name)) return Fail("parse rule '" + shape.name + "' already defined");
    if (known.findFrame(shape.name)) return Fail("'" + shape.name + "' is already a frame name");
    auto options = keyValues(words.subspan(1), kParseKeys);
    if (!options) return std::unexpected(options.error());
    const Token* regex = options->get("regex");
    if (!regex || regex->text.empty()) return Fail("missing regex=\"...\"");
    shape.pattern = regex->text;
    if (const Token* fields = options->get("fields")) {
        for (std::string_view part : split(fields->text, ',')) {
            const auto colon = part.find(':');
            const auto type =
                colon == std::string_view::npos ? std::nullopt : typeNamed(part.substr(colon + 1));
            if (colon == 0 || !type || *type == ArgType::Coords) {
                return Fail("bad field '" + std::string(part) +
                            "' (name:type, type int, double, bool, coord or string)");
            }
            shape.fields.push_back(Field{std::string(part.substr(0, colon)), *type});
        }
    }
    // Compiled only to reject a bad pattern at load, with its line; the adapter compiles its own
    // copy (EP-04), so the model stays free of <regex>.
    std::size_t groups = 0;
    try {
        groups = std::regex(shape.pattern, std::regex::ECMAScript).mark_count();
    } catch (const std::regex_error& e) { return Fail("bad regex: " + std::string(e.what())); }
    if (groups != shape.fields.size()) {
        return Fail("regex has " + std::to_string(groups) + " capture groups but " +
                    std::to_string(shape.fields.size()) + " fields");
    }
    shape.map = EventMap{Target::Custom, shape.name, {}};
    if (auto valid = checkShapeDef(shape); !valid) return Fail(valid.error());
    return shape;
}

constexpr std::string_view kFrameKeys[] = {"open", "close", "body"};

// Compiled only to reject a bad pattern at load, with its line (as a parse rule's).
std::expected<void, std::string> checkPattern(std::string_view role, const std::string& pattern) {
    try {
        (void)std::regex(pattern, std::regex::ECMAScript);
    } catch (const std::regex_error& e) {
        return Fail("bad " + std::string(role) + " regex: " + std::string(e.what()));
    }
    return {};
}

std::expected<FrameDef, std::string> parseFrameLine(std::span<const Token> words,
                                                    const Profile&         known,
                                                    const LoadChecks&      checks) {
    if (words.empty() || words[0].text.find('=') != std::string::npos) {
        return Fail("missing frame name (frame <name> open=\"...\" close=\"...\" [body=\"...\"])");
    }
    FrameDef frame;
    frame.name = words[0].text;
    if (!isName(frame.name)) {
        return Fail("bad frame name '" + frame.name + "' (a letter, then letters, digits, - or _)");
    }
    // A frame's event carries its name as the tag, so the product's tag rule applies.
    if (auto why = objection(checks.shapeName, frame.name)) return Fail(std::move(*why));
    if (known.findFrame(frame.name)) return Fail("frame '" + frame.name + "' already defined");
    if (known.findShape(frame.name)) {
        return Fail("'" + frame.name + "' is already a parse rule name");
    }
    auto options = keyValues(words.subspan(1), kFrameKeys);
    if (!options) return std::unexpected(options.error());
    const Token* open  = options->get("open");
    const Token* close = options->get("close");
    if (!open || open->text.empty()) return Fail("missing open=\"...\"");
    if (!close || close->text.empty()) return Fail("missing close=\"...\"");
    frame.open  = open->text;
    frame.close = close->text;
    if (const Token* body = options->get("body")) {
        if (body->text.empty()) return Fail("empty body=\"...\"");
        frame.body = body->text;
    }
    for (const auto& [role, pattern] :
         {std::pair<std::string_view, const std::string*>{"open", &frame.open},
          {"close", &frame.close}}) {
        if (auto ok = checkPattern(role, *pattern); !ok) return std::unexpected(ok.error());
    }
    if (frame.body) {
        if (auto ok = checkPattern("body", *frame.body); !ok) return std::unexpected(ok.error());
    }
    frame.map = EventMap{Target::Custom, frame.name, {}};
    if (auto valid = checkFrameDef(frame); !valid) return Fail(valid.error());
    return frame;
}

constexpr std::string_view kFieldKeys[] = {"regex", "type"};

std::expected<FrameField, std::string> parseFieldLine(std::span<const Token> words,
                                                      const FrameDef&        frame) {
    if (words.empty() || !isName(words[0].text)) {
        return Fail("expected field <name> regex=\"...\" type=<type>");
    }
    const std::string& name = words[0].text;
    if (std::ranges::contains(frameFields(), name) ||
        std::ranges::any_of(
            frame.fields, [&](const FrameField& capture) { return capture.field.name == name; })) {
        return Fail("frame '" + frame.name + "' already has field '" + name + "'");
    }
    auto options = keyValues(words.subspan(1), kFieldKeys);
    if (!options) return Fail(options.error());
    const Token* regex = options->get("regex");
    if (!regex || regex->text.empty()) return Fail("missing regex=\"...\"");
    const Token* type = options->get("type");
    if (!type) return Fail("missing type=<type>");
    const auto parsed = typeNamed(type->text);
    if (!parsed) return Fail("bad field type '" + type->text + "'");
    if (auto pattern = detail::compileFieldPattern(regex->text); !pattern) {
        return Fail("field '" + name + "': " + pattern.error());
    }
    return FrameField{Field{name, *parsed}, regex->text};
}

std::expected<EventMap, std::string> parseTarget(std::string_view text, std::string_view name,
                                                 const Profile& known, const LoadChecks& checks) {
    if (text == "info") return EventMap{Target::Info, {}, {}};
    if (text == "message") return EventMap{Target::Message, {}, {}};
    if (text.starts_with("custom:") && text.size() > 7) {
        const std::string tag(text.substr(7));
        // A standard tag's fields are checked with the map; any other tag is a rule-like name.
        if (!tag.starts_with(tags::reserved)) {
            if (!isName(tag)) {
                return Fail("bad tag '" + tag + "' (a letter, then letters, digits, - or _)");
            }
            if (auto why = objection(checks.shapeName, tag)) return Fail(std::move(*why));
            // Rule and frame names are tags: another one's name would give two sources one tag.
            if (tag != name && (known.findShape(tag) || known.findFrame(tag))) {
                return Fail("tag '" + tag + "' is already a parse rule or frame name");
            }
        }
        return EventMap{Target::Custom, tag, {}};
    }
    return Fail("bad target '" + std::string(text) + "' (info, message or custom:<tag>)");
}

// Re-targets an earlier parse rule or frame in `into`; validated as a whole before it is set.
std::expected<void, std::string> parseMapLine(std::span<const Token> words, Profile& into,
                                              const LoadChecks& checks) {
    if (words.empty() || words[0].text.find('=') != std::string::npos) {
        return Fail("missing rule or frame name "
                    "(map <name> info|message|custom:<tag> [<to>=<from>...])");
    }
    const std::string& name  = words[0].text;
    auto               shape = std::ranges::find(into.shapes, name, &ShapeDef::name);
    auto               frame = std::ranges::find(into.frames, name, &FrameDef::name);
    if (shape == into.shapes.end() && frame == into.frames.end()) {
        return Fail("no parse rule or frame '" + name + "' to map");
    }
    const EventMap& current = shape != into.shapes.end() ? shape->map : frame->map;
    // The default map marks an unmapped definition, so a map to it is refused below.
    const EventMap unmapped{Target::Custom, name, {}};
    if (current != unmapped) return Fail("'" + name + "' is already mapped");
    if (words.size() < 2) return Fail("missing target (info, message or custom:<tag>)");
    auto map = parseTarget(words[1].text, name, into, checks);
    if (!map) return std::unexpected(map.error());
    for (const Token& word : words.subspan(2)) {
        const auto eq = word.text.find('=');
        if (eq == std::string::npos || eq == 0 || eq + 1 == word.text.size()) {
            return Fail("expected <to>=<from>, got '" + word.text + "'");
        }
        map->fields.push_back(FieldMap{word.text.substr(eq + 1), word.text.substr(0, eq)});
    }
    if (*map == unmapped) return Fail("map '" + name + "' changes nothing");
    if (shape != into.shapes.end()) {
        ShapeDef mapped = *shape;
        mapped.map      = *map;
        if (auto valid = checkShapeDef(mapped); !valid) return Fail(valid.error());
        shape->map = std::move(*map);
    } else {
        FrameDef mapped = *frame;
        mapped.map      = *map;
        if (auto valid = checkFrameDef(mapped); !valid) return Fail(valid.error());
        frame->map = std::move(*map);
    }
    return {};
}

std::expected<void, std::string> parseDocLine(std::span<const Token> words, Profile& into) {
    if (words.empty()) return Fail("missing command name (doc <command> <text>)");
    const std::string& name = words[0].text;
    auto               def  = std::ranges::find(into.commands, name, &CommandDef::name);
    if (def == into.commands.end()) return Fail("no command '" + name + "' to document");
    if (!def->doc.empty()) return Fail("command '" + name + "' already documented");
    std::string text;
    for (const Token& word : words.subspan(1)) text += (text.empty() ? "" : " ") + word.text;
    if (text.empty()) return Fail("missing doc text");
    if (hasControl(text) || text.find('\x7f') != std::string::npos) {
        return Fail("doc text holds a control character");
    }
    def->doc = std::move(text);
    return {};
}

constexpr std::string_view kCapabilityKeys[] = {
    "can_stop", "blocks_host", "enforceable_deadline", "rectangular", "max_multi_pv", "analysis"};

std::expected<void, std::string> parseCapabilitiesLine(std::span<const Token> words,
                                                       Profile&               into) {
    if (words.empty()) {
        return Fail("missing capability key=value (can_stop, blocks_host, enforceable_deadline, "
                    "rectangular, max_multi_pv, analysis)");
    }
    auto options = keyValues(words, kCapabilityKeys);
    if (!options) return std::unexpected(options.error());

    CapabilitiesPatch patch        = into.capabilities;
    auto              parseBoolKey = [&](std::string_view     key,
                            std::optional<bool>& slot) -> std::expected<void, std::string> {
        const Token* token = options->get(key);
        if (!token) return {};
        const auto value = toBool(token->text);
        if (!value) {
            return Fail(std::string(key) + " must be a boolean, got '" + token->text + "'");
        }
        slot = *value;
        return {};
    };
    if (auto ok = parseBoolKey("can_stop", patch.canStop); !ok) return ok;
    if (auto ok = parseBoolKey("blocks_host", patch.blocksHost); !ok) return ok;
    if (auto ok = parseBoolKey("enforceable_deadline", patch.enforceableDeadline); !ok) return ok;
    if (auto ok = parseBoolKey("rectangular", patch.rectangularBoards); !ok) return ok;
    if (auto ok = parseBoolKey("analysis", patch.analysisCommand); !ok) return ok;
    if (const Token* mpv = options->get("max_multi_pv")) {
        const auto value = lex::parseInt(mpv->text);
        if (!value || *value < 0 || *value > std::numeric_limits<int>::max()) {
            return Fail("max_multi_pv must be a non-negative integer, got '" + mpv->text + "'");
        }
        patch.maxMultiPv = static_cast<int>(*value);
    }
    into.capabilities = patch;
    return {};
}

std::expected<OptionDef, std::string> parseOptionLine(std::span<const Token> words,
                                                      const OptionTable&     known) {
    constexpr std::string_view keys[] = {"type", "min", "max", "default", "setter"};
    if (words.empty() || words.front().quoted || !isName(words.front().text)) {
        return Fail("expected an option name");
    }
    const std::string& name = words.front().text;
    if (known.find(name)) return Fail("option '" + name + "' already defined");
    const auto options = keyValues(words.subspan(1), keys);
    if (!options) return Fail(options.error());

    const auto* typeToken = options->get("type");
    const auto  type      = typeToken ? typeNamed(typeToken->text) : std::nullopt;
    if (!type) return Fail("option type must be int, double, bool or string");
    OptionDef def;
    def.schema.name = name;
    switch (*type) {
    case ArgType::Int: def.schema.type = OptionSchema::Type::Int; break;
    case ArgType::Double: def.schema.type = OptionSchema::Type::Double; break;
    case ArgType::Bool: def.schema.type = OptionSchema::Type::Bool; break;
    case ArgType::String: def.schema.type = OptionSchema::Type::String; break;
    default: return Fail("option type must be int, double, bool or string");
    }
    const auto readValue = [&](std::string_view      key,
                               std::optional<Value>& value) -> std::expected<void, std::string> {
        if (const auto* token = options->get(key)) {
            value = fieldValue(*type, token->text);
            if (!value) return Fail("bad option " + std::string(key) + " '" + token->text + "'");
        }
        return {};
    };
    if (auto valid = readValue("min", def.schema.min); !valid) return Fail(valid.error());
    if (auto valid = readValue("max", def.schema.max); !valid) return Fail(valid.error());
    if (auto valid = readValue("default", def.schema.defaultValue); !valid) {
        return Fail(valid.error());
    }
    if (const auto* setter = options->get("setter")) def.setter = setter->text;
    if (auto valid = checkOptionDef(def); !valid) return Fail(valid.error());
    return def;
}

std::optional<LimitField> limitNamed(std::string_view name) {
    if (name == "turnTime") return LimitField::TurnTime;
    if (name == "matchTime") return LimitField::MatchTime;
    if (name == "maxDepth") return LimitField::MaxDepth;
    if (name == "maxNodes") return LimitField::MaxNodes;
    return std::nullopt;
}

std::expected<void, std::string> parseLimitLine(std::span<const Token> words, OptionTable& into) {
    constexpr std::string_view keys[] = {"option"};
    const auto                 field =
        words.empty() || words.front().quoted ? std::nullopt : limitNamed(words.front().text);
    if (!field) return Fail("expected a limit name (turnTime, matchTime, maxDepth, maxNodes)");
    const auto options = keyValues(words.subspan(1), keys);
    if (!options) return Fail(options.error());
    const auto* name = options->get("option");
    if (!name) return Fail("missing option=<name>");
    const auto* def = into.find(name->text);
    if (!def) return Fail("unknown option '" + name->text + "'");
    if (def->schema.type != OptionSchema::Type::Int || def->schema.name == kPvCountOption) {
        return Fail("a limit requires an int option other than pvCount");
    }
    if (!into.limitOptions.try_emplace(*field, name->text).second) {
        return Fail("limit '" + words.front().text + "' already mapped");
    }
    return {};
}

constexpr std::string_view kFatalKeys[] = {"regex"};

std::expected<FatalErrorDef, std::string> parseFatalLine(std::span<const Token> words) {
    if (words.empty()) return Fail("missing regex=\"...\" (fatal regex=\"...\")");
    auto options = keyValues(words, kFatalKeys);
    if (!options) return std::unexpected(options.error());
    const Token* regex = options->get("regex");
    if (!regex || regex->text.empty()) return Fail("missing regex=\"...\"");
    if (auto ok = checkPattern("fatal", regex->text); !ok) return std::unexpected(ok.error());
    FatalErrorDef def{.pattern = regex->text, .source = {}};
    if (auto valid = checkFatalErrorDef(def); !valid) return Fail(valid.error());
    return def;
}

constexpr std::string_view kWinrateKeys[] = {"perspective", "scale"};

std::optional<WinratePerspective> parsePerspective(std::string_view text) noexcept {
    if (text == "side-to-move") return WinratePerspective::SideToMove;
    if (text == "black") return WinratePerspective::Black;
    if (text == "white") return WinratePerspective::White;
    if (text == "unknown") return WinratePerspective::Unknown;
    return std::nullopt;
}

std::expected<void, std::string> parseWinrateLine(std::span<const Token> words, Profile& into) {
    auto options = keyValues(words, kWinrateKeys);
    if (!options) return std::unexpected(options.error());
    const Token* perspective = options->get("perspective");
    const Token* scale       = options->get("scale");
    if (!perspective && !scale) {
        return Fail("missing perspective=<side-to-move|black|white|unknown>");
    }
    auto view = into.winratePerspective;
    if (perspective) {
        const auto parsed = parsePerspective(perspective->text);
        if (!parsed) {
            return Fail("bad perspective '" + perspective->text +
                        "' (side-to-move, black, white or unknown)");
        }
        view = *parsed;
    }
    if (scale) {
        const auto parsed = lex::parseDouble(scale->text);
        if (!parsed || !std::isfinite(*parsed) || *parsed <= 0) {
            return Fail("winrate scale must be a positive finite number, got '" + scale->text +
                        "'");
        }
        into.winrateScale = *parsed;
    }
    into.winratePerspective = view;
    return {};
}

std::optional<BoardRule> parseBoardRule(std::string_view text) noexcept {
    if (text == "freestyle") return BoardRule::Freestyle;
    if (text == "standard") return BoardRule::Standard;
    if (text == "renju") return BoardRule::Renju;
    return std::nullopt;
}

std::optional<OpeningRule> parseOpeningRule(std::string_view text) noexcept {
    if (text == "free") return OpeningRule::FreeOpen;
    if (text == "swap1") return OpeningRule::Swap1;
    if (text == "swap2") return OpeningRule::Swap2;
    return std::nullopt;
}

std::optional<RequestCondition> parseCondition(std::string_view text) noexcept {
    if (text == "always") return RequestCondition::Always;
    if (text == "square") return RequestCondition::Square;
    if (text == "rect") return RequestCondition::Rect;
    if (text == "max_moves") return RequestCondition::MaxMoves;
    if (text == "torus") return RequestCondition::Torus;
    if (text == "empty_board") return RequestCondition::EmptyBoard;
    if (text == "has_board_entries") return RequestCondition::HasBoardEntries;
    if (text == "no_moves") return RequestCondition::NoMoves;
    if (text == "has_moves") return RequestCondition::HasMoves;
    if (text == "has_walls") return RequestCondition::HasWalls;
    if (text == "has_portals") return RequestCondition::HasPortals;
    if (text == "has_root_exclusions") return RequestCondition::HasRootExclusions;
    if (text == "no_root_exclusions") return RequestCondition::NoRootExclusions;
    if (text == "second_move_black") return RequestCondition::SecondMoveBlack;
    if (text == "second_move_white") return RequestCondition::SecondMoveWhite;
    if (text == "explicit_search") return RequestCondition::ExplicitSearch;
    if (text == "multi_pv") return RequestCondition::MultiPv;
    return std::nullopt;
}

std::optional<RequestLoop> parseLoop(std::string_view text) noexcept {
    if (text == "wall") return RequestLoop::Wall;
    if (text == "portal") return RequestLoop::Portal;
    if (text == "root_exclusion") return RequestLoop::RootExclusion;
    return std::nullopt;
}

constexpr std::string_view kRuleMapKeys[] = {"board", "opening", "ext", "value"};

std::expected<RuleMapping, std::string> parseRuleMapLine(std::span<const Token> words,
                                                         const RequestTemplate& known) {
    if (words.empty()) {
        return Fail("missing rule-map keys (board=<board> [opening=<opening>] "
                    "[ext=<k>=<v>,...] value=<text>)");
    }
    auto options = keyValues(words, kRuleMapKeys);
    if (!options) return std::unexpected(options.error());
    const Token* boardToken = options->get("board");
    if (!boardToken) return Fail("missing board=<freestyle|standard|renju>");
    const auto board = parseBoardRule(boardToken->text);
    if (!board) {
        return Fail("bad board rule '" + boardToken->text + "' (freestyle, standard or renju)");
    }
    OpeningRule opening = OpeningRule::FreeOpen;
    if (const Token* openToken = options->get("opening")) {
        const auto parsed = parseOpeningRule(openToken->text);
        if (!parsed) {
            return Fail("bad opening rule '" + openToken->text + "' (free, swap1 or swap2)");
        }
        opening = *parsed;
    }
    const Token* valueToken = options->get("value");
    if (!valueToken || valueToken->text.empty()) return Fail("missing value=<text>");

    RuleMapping mapping;
    mapping.board   = *board;
    mapping.opening = opening;
    mapping.value   = valueToken->text;
    if (const Token* extToken = options->get("ext")) {
        const auto parts = split(extToken->text, ',');
        if (parts.empty()) return Fail("empty ext=");
        for (std::string_view part : parts) {
            const auto eq = part.find('=');
            if (eq == std::string_view::npos || eq == 0 || eq + 1 == part.size()) {
                return Fail("bad rule-map ext '" + std::string(part) + "' (expected key=value)");
            }
            const std::string key(part.substr(0, eq));
            const std::string val(part.substr(eq + 1));
            if (!mapping.extensions.emplace(key, val).second) {
                return Fail("rule-map ext key '" + key + "' given twice");
            }
        }
    }
    if (auto valid = checkRuleMapping(mapping); !valid) return Fail(valid.error());
    for (const RuleMapping& existing : known.rules) {
        if (existing.board == mapping.board && existing.opening == mapping.opening &&
            existing.extensions == mapping.extensions) {
            return Fail("rule-map entry already defined");
        }
    }
    return mapping;
}

constexpr std::string_view kRequestKeys[] = {"when",  "unless", "line", "each",  "limits",
                                             "block", "move",   "wall", "entry", "terminator"};

std::expected<RequestStep, std::string> parseRequestLine(std::span<const Token> words) {
    if (words.empty()) {
        return Fail("missing request step keys (line=, limits=options or block=)");
    }
    auto options = keyValues(words, kRequestKeys);
    if (!options) return std::unexpected(options.error());

    RequestCondition condition = RequestCondition::Always;
    if (const Token* whenToken = options->get("when")) {
        const auto parsed = parseCondition(whenToken->text);
        if (!parsed) return Fail("unknown request condition '" + whenToken->text + "'");
        condition = *parsed;
    }

    std::optional<RequestCondition> unless;
    if (const Token* token = options->get("unless")) {
        unless = parseCondition(token->text);
        if (!unless) return Fail("unknown request condition '" + token->text + "'");
    }

    const Token* lineToken  = options->get("line");
    const Token* limitToken = options->get("limits");
    const Token* blockToken = options->get("block");
    const int    kinds      = (lineToken ? 1 : 0) + (limitToken ? 1 : 0) + (blockToken ? 1 : 0);
    if (kinds != 1) {
        return Fail("request must specify exactly one of line=, limits=options or block=");
    }

    const Token* eachToken  = options->get("each");
    const Token* moveToken  = options->get("move");
    const Token* wallToken  = options->get("wall");
    const Token* entryToken = options->get("entry");
    const Token* termToken  = options->get("terminator");

    RequestStep step;
    if (limitToken) {
        if (limitToken->text != "options") {
            return Fail("limits must be 'options', got '" + limitToken->text + "'");
        }
        if (eachToken || moveToken || wallToken || entryToken || termToken) {
            return Fail("limits=options does not accept each, move, wall, entry or terminator");
        }
        if (unless) return Fail("limits=options does not accept unless");
        step = LimitsStep{condition};
    } else if (lineToken) {
        if (moveToken || wallToken || entryToken || termToken) {
            return Fail("line= does not accept move, wall, entry or terminator");
        }
        if (eachToken) {
            const auto loop = parseLoop(eachToken->text);
            if (!loop) {
                return Fail("unknown request loop '" + eachToken->text +
                            "' (wall, portal or root_exclusion)");
            }
            step = ForEachStep{condition, *loop, lineToken->text, unless};
        } else {
            step = LineStep{condition, lineToken->text, unless};
        }
    } else {
        if (!termToken) return Fail("block= requires terminator=<line>");
        BlockStep block;
        block.condition  = condition;
        block.unless     = unless;
        block.head       = blockToken->text;
        block.terminator = termToken->text;
        if (moveToken) block.moveLine = moveToken->text;
        if (wallToken) block.wallLine = wallToken->text;
        if (eachToken) {
            const auto loop = parseLoop(eachToken->text);
            if (!loop) {
                return Fail("unknown request loop '" + eachToken->text +
                            "' (wall, portal or root_exclusion)");
            }
            block.each = *loop;
        }
        if (entryToken) block.entryLine = entryToken->text;
        step = std::move(block);
    }

    if (auto valid = checkRequestStep(step); !valid) return Fail(valid.error());
    return step;
}

}  // namespace

std::string LoadError::message() const {
    return source.file + ":" + std::to_string(source.line) + ": " + text;
}

LoadResult load(std::string_view file, std::string_view text, Profile& into,
                const LoadChecks& checks) {
    LoadResult  result;
    FrameDef*   fieldFrame = nullptr;
    int         number     = 0;
    std::size_t start      = 0;
    while (start <= text.size()) {
        const auto end  = text.find('\n', start);
        auto       line = text.substr(start, end == std::string_view::npos ? end : end - start);
        start           = end == std::string_view::npos ? text.size() + 1 : end + 1;
        ++number;
        if (line.ends_with('\r')) line.remove_suffix(1);
        Source     source{std::string(file), number};
        const auto fail = [&](std::string message) {
            result.errors.push_back(LoadError{source, std::move(message)});
        };
        auto words = tokenize(stripComment(line));
        if (!words) {
            fieldFrame = nullptr;
            fail(words.error().text + " (column " + std::to_string(words.error().column) + ")");
            continue;
        }
        if (words->empty()) continue;
        const Token&                 head = (*words)[0];
        const std::span<const Token> rest = std::span<const Token>(*words).subspan(1);
        if (head.quoted || head.text != "field") fieldFrame = nullptr;
        if (!head.quoted && head.text == "command") {
            auto def = parseCommandLine(rest, into, checks);
            if (!def) {
                fail(def.error());
                continue;
            }
            def->source = std::move(source);
            into.commands.push_back(std::move(*def));
        } else if (!head.quoted && head.text == "parse") {
            auto shape = parseRuleLine(rest, into, checks);
            if (!shape) {
                fail(shape.error());
                continue;
            }
            shape->source = std::move(source);
            into.shapes.push_back(std::move(*shape));
        } else if (!head.quoted && head.text == "frame") {
            auto frame = parseFrameLine(rest, into, checks);
            if (!frame) {
                fail(frame.error());
                continue;
            }
            frame->source = std::move(source);
            into.frames.push_back(std::move(*frame));
            fieldFrame = &into.frames.back();
        } else if (!head.quoted && head.text == "field") {
            if (!fieldFrame) {
                fail("field must follow its frame or another field of that frame");
                continue;
            }
            auto field = parseFieldLine(rest, *fieldFrame);
            if (field) fieldFrame->fields.push_back(std::move(*field));
            else fail(field.error());
        } else if (!head.quoted && head.text == "map") {
            if (auto mapped = parseMapLine(rest, into, checks); !mapped) fail(mapped.error());
        } else if (!head.quoted && head.text == "doc") {
            if (auto documented = parseDocLine(rest, into); !documented) fail(documented.error());
        } else if (!head.quoted && head.text == "capabilities") {
            if (auto caps = parseCapabilitiesLine(rest, into); !caps) fail(caps.error());
        } else if (!head.quoted && head.text == "option") {
            if (auto def = parseOptionLine(rest, into.options)) {
                into.options.definitions.push_back(std::move(*def));
            } else {
                fail(def.error());
            }
        } else if (!head.quoted && head.text == "limit") {
            if (auto bound = parseLimitLine(rest, into.options); !bound) fail(bound.error());
        } else if (!head.quoted && head.text == "fatal") {
            auto def = parseFatalLine(rest);
            if (!def) {
                fail(def.error());
                continue;
            }
            def->source = std::move(source);
            into.fatalErrors.push_back(std::move(*def));
        } else if (!head.quoted && head.text == "winrate") {
            if (auto wr = parseWinrateLine(rest, into); !wr) fail(wr.error());
        } else if (!head.quoted && head.text == "rule-map") {
            if (auto mapping = parseRuleMapLine(rest, into.request)) {
                into.request.rules.push_back(std::move(*mapping));
            } else {
                fail(mapping.error());
            }
        } else if (!head.quoted && head.text == "request") {
            if (auto step = parseRequestLine(rest)) {
                into.request.steps.push_back(std::move(*step));
            } else {
                fail(step.error());
            }
        } else {
            result.unknown.push_back(UnknownLine{std::move(source), std::move(*words)});
        }
    }
    return result;
}

std::optional<Value> fieldValue(ArgType type, std::string_view text) {
    switch (type) {
    case ArgType::Int:
        if (auto v = lex::parseInt(text)) return Value{*v};
        return std::nullopt;
    case ArgType::Double:
        if (auto v = lex::parseDouble(text)) return Value{*v};
        return std::nullopt;
    case ArgType::Bool:
        if (auto v = toBool(text)) return Value{*v};
        return std::nullopt;
    case ArgType::Coord: {
        const auto coord = lex::parseCoord(text);
        // lex::parseCoord knows no board; keep cells on the largest one.
        if (!coord || coord->x >= Position::kMaxSide || coord->y >= Position::kMaxSide) {
            return std::nullopt;
        }
        return Value{*coord};
    }
    case ArgType::Coords: return std::nullopt;
    case ArgType::String: return Value{std::string(text)};
    case ArgType::Score:
        if (auto score = lex::parseScore(text)) return Value{*score};
        return std::nullopt;
    }
    return std::nullopt;
}

}  // namespace gomo::profile
