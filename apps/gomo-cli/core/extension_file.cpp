#include "core/extension_file.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include "core/coord_notation.hpp"
#include "core/tokenizer.hpp"

namespace gomo::cli {

namespace {

using Fail = std::unexpected<std::string>;

bool isSpace(char c) noexcept { return c == ' ' || c == '\t'; }

bool hasControl(std::string_view text) noexcept {
    return std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) < 0x20; });
}

std::string_view typeName(profile::ArgType type) noexcept {
    switch (type) {
    case profile::ArgType::Int: return "int";
    case profile::ArgType::Double: return "double";
    case profile::ArgType::Bool: return "bool";
    case profile::ArgType::Coord: return "coord";
    case profile::ArgType::Coords: return "coords";
    case profile::ArgType::String: return "string";
    case profile::ArgType::Score: return "score";
    }
    return "string";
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

profile::LoadChecks cliLoadChecks() {
    return profile::LoadChecks{
        .commandName = [](std::string_view name) -> std::optional<std::string> {
            if (std::ranges::contains(commandNames(), name)) {
                return "'" + std::string(name) + "' is a built-in command";
            }
            return std::nullopt;
        },
        // The ABOUT reply is CustomEvent "about": identify() and the stop nudge depend on it.
        .shapeName = [](std::string_view name) -> std::optional<std::string> {
            if (name == "about") return "'about' is reserved for the engine identification";
            return std::nullopt;
        },
    };
}

std::vector<profile::LoadError> loadExtensionFile(std::string_view file, std::string_view text,
                                                  Extensions& into) {
    auto result = profile::load(file, text, into.profile, cliLoadChecks());
    auto errors = std::move(result.errors);
    for (const profile::UnknownLine& line : result.unknown) {
        const Token&                 head = line.words.front();
        const std::span<const Token> rest = std::span<const Token>(line.words).subspan(1);
        const auto fail = [&](std::string message) { errors.push_back({line.source, message}); };
        if (head.quoted || (head.text != "rule" && head.text != "layout")) {
            fail("unknown definition '" + head.text +
                 "' (command, parse, frame, map, doc, rule, layout)");
            continue;
        }
        auto entries =
            parseEntries(head.text == "rule" ? ExtTarget::Rule : ExtTarget::Layout, rest);
        if (!entries) {
            fail(entries.error());
            continue;
        }
        for (auto& entry : *entries) {
            entry.source = line.source;
            into.entries.push_back(std::move(entry));
        }
    }
    // The loader and the entries report separately; the user reads them in line order.
    std::ranges::stable_sort(errors, {}, [](const profile::LoadError& e) { return e.source.line; });
    return errors;
}

std::expected<std::vector<Value>, std::string> commandArgs(const profile::CommandDef&   def,
                                                           std::span<const std::string> args,
                                                           int boardWidth, int boardHeight) {
    using profile::ArgType;
    const bool        many  = !def.args.empty() && def.args.back() == ArgType::Coords;
    const std::size_t fixed = def.args.size();
    if (many ? args.size() < fixed : args.size() != fixed) {
        std::string types;
        for (ArgType t : def.args) types += " <" + std::string(typeName(t)) + ">";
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
        const ArgType type = def.args[std::min(i, fixed - 1)];
        if (type == ArgType::Coords) {
            std::vector<Coord> cells;
            for (; i < args.size(); ++i) {
                auto c = cell(args[i]);
                if (!c) return std::unexpected(c.error());
                cells.push_back(*c);
            }
            values.emplace_back(std::move(cells));
            break;
        }
        if (type == ArgType::Coord) {
            auto c = cell(args[i]);
            if (!c) return std::unexpected(c.error());
            values.emplace_back(*c);
            continue;
        }
        auto value = profile::fieldValue(type, args[i]);
        if (!value) {
            return Fail(def.name + ": argument " + std::to_string(i + 1) + " must be " +
                        std::string(typeName(type)) + ", got '" + args[i] + "'");
        }
        values.push_back(std::move(*value));
    }
    return values;
}

std::string extensionHelp(const profile::CommandDef& def) {
    std::string line = def.name;
    for (std::size_t i = 0; i < def.args.size(); ++i) {
        line += " <" + std::string(typeName(def.args[i])) + ">";
        if (def.args[i] == profile::ArgType::Coords && i + 1 == def.args.size()) line += "...";
    }
    if (!def.doc.empty()) line += " -- " + def.doc;
    return line;
}

}  // namespace gomo::cli
