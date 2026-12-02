#include "gomo/gomocup/gomocup_profile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <regex>
#include <utility>
#include <variant>

#include "gomo/core/line_shape.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/parse/shape_parser.hpp"
#include "gomo/profile/frames.hpp"
#include "gomo/profile/shapes.hpp"

namespace gomo {

namespace {

// The terminal samples of the extension-file check (CLI-09); its wording is pinned by tests.
constexpr std::string_view kTerminalSamples[] = {
    "7,7",
    "0,0",
    "14,14",
    "19,19",
    "SWAP",
    "ERROR",
    "ERROR Unknown command: YXVCF",
    "ERROR No valid analyze move",
    R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")"};

}  // namespace

std::span<const std::string_view> gomocupTerminalSamples() { return kTerminalSamples; }

std::vector<profile::LoadError> dropGomocupTerminalShapes(profile::Profile& profile) {
    std::vector<profile::LoadError> errors;
    std::erase_if(profile.shapes, [&](const profile::ShapeDef& shape) {
        std::regex regex;
        try {
            regex = std::regex(shape.pattern, std::regex::ECMAScript);
        } catch (const std::regex_error&) { return false; }
        for (std::string_view line : kTerminalSamples) {
            if (!std::regex_search(line.begin(), line.end(), regex)) continue;
            errors.push_back(profile::LoadError{
                shape.source,
                "parse rule '" + shape.name + "' matches the Gomocup line '" + std::string(line) +
                    "' (a rule may not claim moves, SWAP, ERROR or the ABOUT reply)"});
            return true;
        }
        return false;
    });
    return errors;
}

std::expected<parse::LineParser, std::string> gomocupProfileParser(const profile::Profile& profile,
                                                                   parse::LineParser protect) {
    auto user = profile::userShapes(profile);
    if (!user) return std::unexpected(std::move(user.error()));
    if (user->empty()) return parse::LineParser{};
    using grammar::Tier;
    grammar::ShapeSet shapes;
    // ShapeSet::add only fails on a malformed shape; parserShape with a parser and userShapes'
    // custom shapes are well formed.
    static_cast<void>(shapes.add(Tier::Terminal,
                                 parse::parserShape("gomocup-terminal", [](std::string_view line) {
                                     auto event = parse::parseGomocupLine(line);
                                     if (isTerminal(event)) return event;
                                     return SearchEvent{UnparsedEvent{std::string{line}}};
                                 })));
    if (protect) {
        static_cast<void>(
            shapes.add(Tier::Terminal, parse::parserShape("protected", std::move(protect))));
    }
    for (grammar::LineShape& shape : *user) {
        static_cast<void>(shapes.add(Tier::User, std::move(shape)));
    }
    // Immutable after this point: every copy of the parser shares it.
    auto shared = std::make_shared<const grammar::ShapeSet>(std::move(shapes));
    return parse::LineParser{[shared](std::string_view line) {
        auto result = shared->match(line);
        if (result.tier == Tier::Terminal) return SearchEvent{UnparsedEvent{std::string{line}}};
        return std::move(result.event);
    }};
}

std::expected<GomocupFrames, std::string> gomocupProfileFrames(const profile::Profile& profile,
                                                               parse::LineParser       protect) {
    auto kinds = profile::userFrames(profile);
    if (!kinds) return std::unexpected(std::move(kinds.error()));
    GomocupFrames frames;
    if (kinds->empty()) return frames;
    std::vector<profile::FrameMapper> mappers;
    mappers.reserve(profile.frames.size());
    for (const profile::FrameDef& def : profile.frames) {
        auto mapper = profile::compileFrameMapper(def, profile.winrateScale);
        if (!mapper) return std::unexpected(std::move(mapper.error()));
        mappers.push_back(std::move(*mapper));
    }
    for (parse::FrameKind& kind : *kinds) {
        const std::string name = kind.name;
        if (auto added = frames.framer.add(std::move(kind)); !added) {
            return std::unexpected(name + ": " + added.error());
        }
    }
    // GomocupEngine adds this test too; here it makes the frames right on their own.
    static_cast<void>(
        frames.framer.addTerminal(parse::codeLine("gomocup-terminal", [](std::string_view line) {
            return isTerminal(parse::parseGomocupLine(line));
        })));
    if (protect) {
        static_cast<void>(frames.framer.addTerminal(
            parse::codeLine("protected", [protect = std::move(protect)](std::string_view line) {
                return !std::holds_alternative<UnparsedEvent>(protect(line));
            })));
    }
    // Frame::kind indexes the profile's frames: the Framer holds only these kinds, in this order.
    frames.toEvent = [mappers = std::move(mappers)](const parse::Frame& frame) {
        return mappers.at(frame.kind)(frame);
    };
    return frames;
}

Capabilities gomocupProfileCapabilities(const profile::Profile& profile) noexcept {
    return profile.capabilities.resolve(GomocupEngine::defaultCapabilities());
}

std::expected<profile::FatalErrorMatcher, std::string> gomocupProfileFatalErrors(
    const profile::Profile& profile) {
    return profile::fatalErrorMatcher(profile);
}

std::expected<RequestEncoder, std::string> gomocupProfileRequestEncoder(
    const profile::Profile& profile) {
    return profile::requestEncoder(profile);
}

encode::BlockRule gomocupProfileBlocks(const profile::Profile& profile) {
    encode::BlockRule rule = encode::gomocupBlocks();
    for (const profile::RequestStep& step : profile.request.steps) {
        const auto* block = std::get_if<profile::BlockStep>(&step);
        if (!block || block->terminator != rule.terminator) continue;
        if (!std::ranges::contains(rule.heads, block->head)) rule.heads.push_back(block->head);
    }
    return rule;
}

}  // namespace gomo

namespace gomo::encode {

namespace {

bool onBoard(Coord c, const Position& position) {
    return c.x >= 0 && c.y >= 0 && c.x < position.width() && c.y < position.height();
}

bool hasControl(std::string_view text) {
    return std::ranges::any_of(
        text, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == '\x7f'; });
}

// True if `value` is what an argument of `type` must be (profileCommand's doc).
bool fits(profile::ArgType type, const Value& value, const Position& position) {
    using profile::ArgType;
    switch (type) {
    case ArgType::Score: return false;
    case ArgType::Int: return std::holds_alternative<std::int64_t>(value);
    case ArgType::Double: {
        // NaN or an infinity would go on the wire as text no engine reads as a number.
        const auto* d = std::get_if<double>(&value);
        return d && std::isfinite(*d);
    }
    case ArgType::Bool: return std::holds_alternative<bool>(value);
    case ArgType::Coord: {
        const auto* c = std::get_if<Coord>(&value);
        return c && onBoard(*c, position);
    }
    case ArgType::Coords: {
        const auto* cells = std::get_if<std::vector<Coord>>(&value);
        return cells && !cells->empty() &&
               std::ranges::all_of(*cells, [&](Coord c) { return onBoard(c, position); });
    }
    case ArgType::String: {
        const auto* s = std::get_if<std::string>(&value);
        return s && !hasControl(*s);
    }
    }
    return false;
}

}  // namespace

std::expected<Command, EngineError> profileCommand(const profile::CommandDef& def,
                                                   std::span<const Value>     args,
                                                   const SearchRequest&       request) {
    if (!profile::checkCommandDef(def)) return std::unexpected(EngineError::Unsupported);
    if (args.size() != def.args.size()) return std::unexpected(EngineError::Unsupported);
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (!fits(def.args[i], args[i], request.position)) {
            return std::unexpected(EngineError::Unsupported);
        }
    }

    std::vector<std::string> lines;
    const auto               walls = gomocupWallLines(request.position.layout());
    if (def.setupPosition) {
        auto setup = gomocupSetupLines(request);
        if (!setup) return std::unexpected(setup.error());
        lines = std::move(*setup);
        // YXBOARD sets the position without a search, as for YXANALZ.
        auto block = boardBlock("YXBOARD", request.position.moves(), walls);
        lines.insert(lines.end(), block.begin(), block.end());
    }
    std::string head = def.head;
    for (const Value& arg : args) head += " " + format(arg);
    lines.push_back(std::move(head));
    if (def.blockPosition) {
        // boardBlock's own head and DONE are dropped: the definition names its terminator.
        const auto block = boardBlock("", request.position.moves(), walls);
        lines.insert(lines.end(), block.begin() + 1, block.end() - 1);
    }
    if (def.terminator) lines.push_back(*def.terminator);
    Command command;
    command.lines = std::move(lines);
    return command;
}

}  // namespace gomo::encode
