#include "to_profile.hpp"

namespace gomo::cli::legacy_ext {

namespace {

// The casts below rely on the two enums listing the same types in the same order.
static_assert(static_cast<int>(ExtType::Int) == static_cast<int>(profile::ArgType::Int) &&
              static_cast<int>(ExtType::Double) == static_cast<int>(profile::ArgType::Double) &&
              static_cast<int>(ExtType::Bool) == static_cast<int>(profile::ArgType::Bool) &&
              static_cast<int>(ExtType::Coord) == static_cast<int>(profile::ArgType::Coord) &&
              static_cast<int>(ExtType::Coords) == static_cast<int>(profile::ArgType::Coords) &&
              static_cast<int>(ExtType::String) == static_cast<int>(profile::ArgType::String));

profile::Source source(const ExtSource& s) { return {s.file, s.line}; }

}  // namespace

profile::CommandDef toProfile(const ExtCommandDef& def) {
    profile::CommandDef out{.name          = def.name,
                            .head          = def.head,
                            .setupPosition = def.setupPosition,
                            .blockPosition = def.blockPosition,
                            .terminator    = def.terminator,
                            .force         = def.force,
                            .source        = source(def.source)};
    for (ExtType t : def.args) out.args.push_back(static_cast<profile::ArgType>(t));
    if (def.until) {
        out.until = profile::Until{def.until->terminal, def.until->error, def.until->customTags,
                                   def.until->tokens};
    }
    return out;
}

profile::ShapeDef toProfile(const ExtParseRule& rule) {
    profile::ShapeDef out{.name    = rule.tag,
                          .pattern = rule.pattern,
                          .map     = {profile::Target::Custom, rule.tag, {}},
                          .source  = source(rule.source)};
    for (const auto& f : rule.fields) {
        out.fields.push_back({f.name, static_cast<profile::ArgType>(f.type)});
    }
    return out;
}

profile::Profile toProfile(const Extensions& extensions) {
    profile::Profile out;
    for (const auto& def : extensions.commands) out.commands.push_back(toProfile(def));
    for (const auto& rule : extensions.parseRules) out.shapes.push_back(toProfile(rule));
    return out;
}

}  // namespace gomo::cli::legacy_ext
