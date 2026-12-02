#include "gomo/profile/profile.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <set>

namespace gomo::profile {
namespace {

using Fail = std::unexpected<std::string>;

constexpr std::array kInt{ArgType::Int};
constexpr std::array kScore{ArgType::Int, ArgType::Score};
constexpr std::array kDouble{ArgType::Double};
constexpr std::array kCell{ArgType::Coord};
constexpr std::array kLine{ArgType::Coord, ArgType::Coords};

constexpr std::array kInfoFields{
    InfoField{"depth", kInt},
    InfoField{"nodes", kInt},
    InfoField{"elapsed", kInt},
    InfoField{"score", kScore},
    InfoField{"mate", kInt},
    InfoField{"pv", kLine},
    InfoField{"pvCount", kInt},
    InfoField{"candidate.rank", kInt},
    InfoField{"candidate.index", kInt},
    InfoField{"candidate.move", kCell},
    InfoField{"candidate.score", kScore},
    InfoField{"candidate.mate", kInt},
    InfoField{"candidate.visits", kInt},
    InfoField{"candidate.winrate", kDouble},
    InfoField{"candidate.drawrate", kDouble},
    InfoField{"candidate.pv", kLine},
};

constexpr std::array<std::string_view, 3> kFrameFields{"open", "lines", "close"};

constexpr std::array kCellFields{
    StandardField{"coord", ArgType::Coord, true},
    StandardField{"label", ArgType::String, false},
    StandardField{"value", std::nullopt, false},
};
constexpr std::array kStatusFields{
    StandardField{"key", ArgType::String, true},
    StandardField{"value", std::nullopt, true},
};
constexpr std::array kProgressFields{
    StandardField{"done", ArgType::Int, true},
    StandardField{"total", ArgType::Int, false},
    StandardField{"text", ArgType::String, false},
};

bool hasControl(std::string_view text) {
    return std::ranges::any_of(
        text, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == '\x7f'; });
}

const InfoField* findInfo(std::string_view name) {
    const auto it = std::ranges::find(kInfoFields, name, &InfoField::name);
    return it == kInfoFields.end() ? nullptr : &*it;
}

const Field* findField(const ShapeDef& shape, std::string_view name) {
    auto it = std::ranges::find(shape.fields, name, &Field::name);
    return it == shape.fields.end() ? nullptr : &*it;
}

std::string_view typeName(ArgType type) {
    switch (type) {
    case ArgType::Int: return "int";
    case ArgType::Double: return "double";
    case ArgType::Bool: return "bool";
    case ArgType::Coord: return "coord";
    case ArgType::Coords: return "coords";
    case ArgType::String: return "string";
    case ArgType::Score: return "score";
    }
    return "string";
}

// The (name, type) pairs a Custom map produces: the table's renames, or every field as is.
std::vector<std::pair<std::string, ArgType>> customOutput(const ShapeDef& shape) {
    std::vector<std::pair<std::string, ArgType>> out;
    if (shape.map.fields.empty()) {
        for (const Field& field : shape.fields) out.emplace_back(field.name, field.type);
    } else {
        for (const FieldMap& entry : shape.map.fields) {
            if (const Field* field = findField(shape, entry.from)) {
                out.emplace_back(entry.to, field->type);
            }
        }
    }
    return out;
}

std::expected<void, std::string> checkStandardTag(const ShapeDef& shape) {
    const std::string&             tag  = shape.map.tag;
    std::span<const StandardField> spec = standardFields(tag);
    if (spec.empty()) return Fail(shape.name + ": tag '" + tag + "' is reserved (gomo.*)");
    const auto out = customOutput(shape);
    for (const auto& [name, type] : out) {
        const auto it = std::ranges::find(spec, std::string_view{name}, &StandardField::name);
        if (it == spec.end()) {
            return Fail(shape.name + ": " + tag + " has no field '" + name + "'");
        }
        if (it->type && *it->type != type) {
            return Fail(shape.name + ": " + tag + " field '" + name + "' must be " +
                        std::string(typeName(*it->type)));
        }
    }
    for (const StandardField& field : spec) {
        const bool present =
            std::ranges::any_of(out, [&](const auto& p) { return p.first == field.name; });
        if (field.required && !present) {
            return Fail(shape.name + ": " + tag + " needs field '" + std::string(field.name) + "'");
        }
    }
    return {};
}

// Typed reads of a Value for a target of a checked type; empty when it does not fit.
std::optional<std::int64_t> asInt(const Value& value) {
    if (const auto* v = std::get_if<std::int64_t>(&value)) return *v;
    return std::nullopt;
}

std::optional<int> asSmallInt(const Value& value) {
    auto v = asInt(value);
    if (!v || *v < std::numeric_limits<int>::min() || *v > std::numeric_limits<int>::max()) {
        return std::nullopt;
    }
    return static_cast<int>(*v);
}

std::optional<Score> asMate(const Value& value) {
    auto v = asSmallInt(value);
    if (!v || *v == std::numeric_limits<int>::min()) return std::nullopt;
    return *v >= 0 ? Score{Score::Kind::MateIn, *v} : Score{Score::Kind::MatedIn, -*v};
}

std::optional<Score> asScore(const Value& value) {
    if (const auto* score = std::get_if<Score>(&value)) return *score;
    if (auto eval = asSmallInt(value)) return Score{Score::Kind::Eval, *eval};
    return std::nullopt;
}

std::optional<std::vector<Coord>> asLine(const Value& value) {
    if (const auto* v = std::get_if<Coord>(&value)) return std::vector<Coord>{*v};
    if (const auto* v = std::get_if<std::vector<Coord>>(&value)) return *v;
    return std::nullopt;
}

// Writes `value` into the InfoEvent target `to`; `candidate` collects the candidate.* targets.
void setInfo(InfoEvent& info, Candidate& candidate, bool& hasCandidate, std::string_view to,
             const Value& value, std::optional<double> winrateScale) {
    auto setCandidate = [&](auto& slot, auto read) {
        if (auto v = read(value)) {
            slot         = std::move(*v);
            hasCandidate = true;
        }
    };
    if (to == "depth") {
        if (auto v = asSmallInt(value)) info.depth = *v;
    } else if (to == "nodes") {
        if (auto v = asInt(value)) info.nodes = *v;
    } else if (to == "elapsed") {
        if (auto v = asInt(value)) info.elapsed = std::chrono::milliseconds{*v};
    } else if (to == "score") {
        if (auto v = asScore(value)) info.score = *v;
    } else if (to == "mate") {
        if (auto v = asMate(value)) info.score = *v;
    } else if (to == "pv") {
        if (auto v = asLine(value)) info.principalVariation = std::move(*v);
    } else if (to == "pvCount") {
        if (auto v = asSmallInt(value); v && *v > 0) info.pvCount = *v;
    } else if (to == "candidate.rank") {
        setCandidate(candidate.rank, asSmallInt);
    } else if (to == "candidate.index") {
        if (auto v = asSmallInt(value); v && *v >= 0 && *v < std::numeric_limits<int>::max()) {
            candidate.rank = *v + 1;
            hasCandidate   = true;
        }
    } else if (to == "candidate.move") {
        if (const auto* v = std::get_if<Coord>(&value)) {
            candidate.move = *v;
            hasCandidate   = true;
        }
    } else if (to == "candidate.score") {
        setCandidate(candidate.score, asScore);
    } else if (to == "candidate.mate") {
        setCandidate(candidate.score, asMate);
    } else if (to == "candidate.visits") {
        setCandidate(candidate.visits, asInt);
    } else if (to == "candidate.winrate") {
        setCandidate(candidate.winrate, [&](const Value& field) -> std::optional<double> {
            const auto* rate = std::get_if<double>(&field);
            if (!rate) return std::nullopt;
            if (!winrateScale) return *rate;
            const double scale = *winrateScale;
            if (std::isfinite(scale) && scale > 0 && *rate >= 0 && *rate <= scale) {
                return *rate / scale;
            }
            return std::nullopt;
        });
    } else if (to == "candidate.drawrate") {
        if (const auto* v = std::get_if<double>(&value)) {
            candidate.drawrate = *v;
            hasCandidate       = true;
        }
    } else if (to == "candidate.pv") {
        setCandidate(candidate.principalVariation, asLine);
    }
}

const Value* lookup(std::span<const std::pair<std::string, Value>> fields, std::string_view name) {
    auto it = std::ranges::find(fields, name, &std::pair<std::string, Value>::first);
    return it == fields.end() ? nullptr : &it->second;
}

}  // namespace

bool CapabilitiesPatch::empty() const noexcept {
    return !canStop && !blocksHost && !enforceableDeadline && !rectangularBoards && !maxMultiPv &&
           !analysisCommand;
}

Capabilities CapabilitiesPatch::resolve(Capabilities defaults) const noexcept {
    Capabilities out = defaults;
    if (canStop) out.canStop = *canStop;
    if (blocksHost) out.blocksHost = *blocksHost;
    if (enforceableDeadline) {
        out.enforceableDeadline = *enforceableDeadline;
    } else if (!out.canStop && out.blocksHost) {
        // ADR-06 / ADR-08: an engine that cannot stop and blocks the host cannot enforce deadlines.
        out.enforceableDeadline = false;
    }
    if (rectangularBoards) out.rectangularBoards = *rectangularBoards;
    if (maxMultiPv) out.maxMultiPv = *maxMultiPv;
    if (analysisCommand) out.analysisCommand = *analysisCommand;
    return out;
}

const CommandDef* Profile::find(std::string_view name) const {
    auto it = std::ranges::find(commands, name, &CommandDef::name);
    return it == commands.end() ? nullptr : &*it;
}

std::vector<std::string> Profile::commandNames() const {
    std::vector<std::string> names;
    names.reserve(commands.size());
    for (const CommandDef& def : commands) names.push_back(def.name);
    return names;
}

const ShapeDef* Profile::findShape(std::string_view name) const {
    auto it = std::ranges::find(shapes, name, &ShapeDef::name);
    return it == shapes.end() ? nullptr : &*it;
}

const FrameDef* Profile::findFrame(std::string_view name) const {
    auto it = std::ranges::find(frames, name, &FrameDef::name);
    return it == frames.end() ? nullptr : &*it;
}

std::span<const std::string_view> frameFields() { return kFrameFields; }

std::span<const InfoField> infoFields() { return kInfoFields; }

std::span<const StandardField> standardFields(std::string_view tag) {
    if (tag == tags::cell) return kCellFields;
    if (tag == tags::status) return kStatusFields;
    if (tag == tags::progress) return kProgressFields;
    return {};
}

std::expected<void, std::string> checkCommandDef(const CommandDef& def) {
    if (def.name.empty()) return Fail("command has no name");
    if (hasControl(def.name)) return Fail(def.name + ": name holds a control character");
    if (def.head.empty()) return Fail(def.name + ": command has no head");
    if (hasControl(def.head)) return Fail(def.name + ": head holds a control character");
    if (def.terminator && (def.terminator->empty() || hasControl(*def.terminator))) {
        return Fail(def.name + ": bad terminator");
    }
    if (hasControl(def.doc)) return Fail(def.name + ": doc holds a control character");
    if (std::ranges::contains(def.args, ArgType::Score)) {
        return Fail(def.name + ": score is an output field type");
    }
    for (std::size_t i = 0; i + 1 < def.args.size(); ++i) {
        if (def.args[i] == ArgType::Coords) return Fail(def.name + ": coords must be last");
    }
    if (def.until && !def.until->terminal && !def.until->error && def.until->customTags.empty() &&
        def.until->tokens.empty()) {
        return Fail(def.name + ": empty until");
    }
    return {};
}

std::expected<void, std::string> checkShapeDef(const ShapeDef& shape) {
    if (shape.name.empty()) return Fail("shape has no name");
    if (shape.pattern.empty()) return Fail(shape.name + ": shape has no pattern");
    std::set<std::string_view> names;
    for (const Field& field : shape.fields) {
        if (field.name.empty()) return Fail(shape.name + ": a field has no name");
        if (!names.insert(field.name).second) {
            return Fail(shape.name + ": field '" + field.name + "' declared twice");
        }
    }
    std::set<std::string_view> targets;
    for (const FieldMap& entry : shape.map.fields) {
        if (!findField(shape, entry.from)) {
            return Fail(shape.name + ": no field '" + entry.from + "' to map");
        }
        if (entry.to.empty()) return Fail(shape.name + ": '" + entry.from + "' maps to nothing");
        if (!targets.insert(entry.to).second) {
            return Fail(shape.name + ": target '" + entry.to + "' filled twice");
        }
    }
    const EventMap& map = shape.map;
    switch (map.target) {
    case Target::Custom:
        if (map.tag.empty()) return Fail(shape.name + ": custom target has no tag");
        if (map.tag.starts_with(tags::reserved)) return checkStandardTag(shape);
        return {};
    case Target::Info:
        if (!map.tag.empty()) return Fail(shape.name + ": info target takes no tag");
        for (const FieldMap& entry : map.fields) {
            const InfoField* info = findInfo(entry.to);
            if (!info) return Fail(shape.name + ": info has no field '" + entry.to + "'");
            const ArgType type = findField(shape, entry.from)->type;
            if (std::ranges::find(info->types, type) == info->types.end()) {
                return Fail(shape.name + ": " + std::string(typeName(type)) + " field '" +
                            entry.from + "' cannot fill info '" + entry.to + "'");
            }
        }
        if (targets.contains("score") && targets.contains("mate")) {
            return Fail(shape.name + ": score and mate both fill the score");
        }
        if (targets.contains("candidate.score") && targets.contains("candidate.mate")) {
            return Fail(shape.name + ": candidate.score and candidate.mate both fill one score");
        }
        if (targets.contains("candidate.rank") && targets.contains("candidate.index")) {
            return Fail(shape.name + ": candidate.rank and candidate.index both fill the rank");
        }
        return {};
    case Target::Message:
        if (!map.tag.empty()) return Fail(shape.name + ": message target takes no tag");
        if (map.fields.size() != 1 || map.fields.front().to != "text") {
            return Fail(shape.name + ": message maps exactly one field to 'text'");
        }
        return {};
    }
    return Fail(shape.name + ": unknown target");
}

std::expected<void, std::string> checkFrameDef(const FrameDef& frame) {
    if (frame.name.empty()) return Fail("frame has no name");
    if (frame.open.empty()) return Fail(frame.name + ": frame has no open pattern");
    if (frame.close.empty()) return Fail(frame.name + ": frame has no close pattern");
    if (frame.body && frame.body->empty()) return Fail(frame.name + ": empty body pattern");
    // The map is checked as a shape's would be, including the frame's built-in fields.
    ShapeDef shape{.name = frame.name, .pattern = frame.open, .fields = {}, .map = frame.map};
    for (std::string_view field : kFrameFields) {
        shape.fields.push_back(Field{std::string(field), ArgType::String});
    }
    for (const FrameField& capture : frame.fields) {
        if (capture.pattern.empty()) {
            return Fail(frame.name + ": empty regex for field '" + capture.field.name + "'");
        }
        shape.fields.push_back(capture.field);
    }
    return checkShapeDef(shape);
}

std::expected<void, std::string> checkFatalErrorDef(const FatalErrorDef& def) {
    if (def.pattern.empty()) return Fail("fatal error rule has no pattern");
    return {};
}

SearchEvent toEvent(const EventMap& map, std::span<const std::pair<std::string, Value>> fields,
                    std::optional<double> winrateScale) {
    switch (map.target) {
    case Target::Info: {
        InfoEvent info;
        Candidate candidate;
        bool      hasCandidate = false;
        for (const FieldMap& entry : map.fields) {
            if (const Value* value = lookup(fields, entry.from)) {
                setInfo(info, candidate, hasCandidate, entry.to, *value, winrateScale);
            }
        }
        if (hasCandidate) info.candidates.push_back(std::move(candidate));
        return info;
    }
    case Target::Message: {
        MessageEvent message;
        for (const FieldMap& entry : map.fields) {
            if (entry.to != "text") continue;
            if (const Value* value = lookup(fields, entry.from)) message.text = format(*value);
        }
        return message;
    }
    case Target::Custom: break;
    }
    CustomEvent custom{map.tag, {}};
    if (map.fields.empty()) {
        // Copy-construct each field: assign() trips GCC 15 -O3 free-nonheap-object (as BUILD-01).
        for (const auto& field : fields) custom.fields.push_back(field);
    } else {
        for (const FieldMap& entry : map.fields) {
            if (const Value* value = lookup(fields, entry.from)) {
                custom.fields.emplace_back(entry.to, *value);
            }
        }
    }
    return custom;
}

}  // namespace gomo::profile
