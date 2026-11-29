// EP-03: profile::load against gomo-cli's parseExtensionFile on the CLI-09 rows. Same definitions
// and the same messages, with gomo-cli's product words given through LoadChecks; rule/layout and
// unknown heads come back as unknown lines. Intended differences are explicit rows.
#include <doctest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "gomo/profile/loader.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"

namespace cli     = gomo::cli;
namespace old     = gomo::cli::legacy_ext;
namespace profile = gomo::profile;

namespace {

// The gomo-cli product rules the library leaves to its caller, worded as gomo-cli words them.
const profile::LoadChecks kCliChecks{
    .commandName = [](std::string_view name) -> std::optional<std::string> {
        if (std::ranges::contains(cli::commandNames(), name)) {
            return "'" + std::string(name) + "' is a built-in command";
        }
        return std::nullopt;
    },
    .shapeName = [](std::string_view name) -> std::optional<std::string> {
        if (name == "about") return "'about' is reserved for the engine identification";
        return std::nullopt;
    },
};

// The casts below rely on the two enums listing the same types in the same order.
static_assert(static_cast<int>(old::ExtType::String) ==
                  static_cast<int>(profile::ArgType::String) &&
              static_cast<int>(old::ExtType::Coords) == static_cast<int>(profile::ArgType::Coords));

profile::Source source(const old::ExtSource& s) { return {s.file, s.line}; }

profile::CommandDef convert(const old::ExtCommandDef& d) {
    profile::CommandDef out{.name          = d.name,
                            .head          = d.head,
                            .setupPosition = d.setupPosition,
                            .blockPosition = d.blockPosition,
                            .terminator    = d.terminator,
                            .force         = d.force,
                            .source        = source(d.source)};
    for (old::ExtType t : d.args) out.args.push_back(static_cast<profile::ArgType>(t));
    if (d.until) {
        out.until =
            profile::Until{d.until->terminal, d.until->error, d.until->customTags, d.until->tokens};
    }
    return out;
}

profile::ShapeDef convert(const old::ExtParseRule& r) {
    profile::ShapeDef out{.name    = r.tag,
                          .pattern = r.pattern,
                          .map     = {profile::Target::Custom, r.tag, {}},
                          .source  = source(r.source)};
    for (const auto& f : r.fields) {
        out.fields.push_back({f.name, static_cast<profile::ArgType>(f.type)});
    }
    return out;
}

struct Outcome {
    std::vector<std::string> errors;
    std::vector<int>         unknownLines;  // library only: lines left to the caller
    profile::Profile         defs;
};

Outcome viaCli(const std::vector<std::pair<std::string, std::string>>& files) {
    old::Extensions ext;
    Outcome         out;
    for (const auto& [file, text] : files) {
        for (const auto& e : old::parseExtensionFile(file, text, ext)) {
            out.errors.push_back(e.message());
        }
    }
    for (const auto& d : ext.commands) out.defs.commands.push_back(convert(d));
    for (const auto& r : ext.parseRules) out.defs.shapes.push_back(convert(r));
    return out;
}

Outcome viaLibrary(const std::vector<std::pair<std::string, std::string>>& files) {
    Outcome out;
    for (const auto& [file, text] : files) {
        auto result = profile::load(file, text, out.defs, kCliChecks);
        for (const auto& e : result.errors) out.errors.push_back(e.message());
        for (const auto& u : result.unknown) out.unknownLines.push_back(u.source.line);
    }
    return out;
}

void same(const std::vector<std::pair<std::string, std::string>>& files) {
    const Outcome a = viaCli(files);
    const Outcome b = viaLibrary(files);
    CHECK(b.errors == a.errors);
    CHECK(b.unknownLines.empty());
    CHECK(b.defs.commands == a.defs.commands);
    CHECK(b.defs.shapes == a.defs.shapes);
}

}  // namespace

TEST_CASE("ep03_oracle: command and parse lines load the same as in gomo-cli") {
    const std::vector<std::string> lines{
        // cli09_load
        "command vcn name=YXVCN args=int setup=position until=terminal|error force=yes",
        R"(command info-thread  name="INFO VCTHREAD"  args=int   # INFO VCTHREAD 2)",
        "command vcf name=YXVCF block=position terminator=DONE until=none",
        R"(command forbid name=YXSHOWFORBID until="custom:forbid|token:FORBID x|error")",
        "command mix name=X args=double,bool,string,coord,coords force=no",
        "# a comment\n\n   \t\nparse realtime regex=\"^MESSAGE REALTIME (\\w+) (\\d+),(\\d+)\" "
        "fields=kind:string,x:int,y:int\r\n",
        // cli09_malformed, command and parse heads
        "command",
        "command vcn",
        "command vcn name=\"  \"",
        "command go name=X",
        "command 9x name=X",
        "command a name=X color=red",
        "command a name=X name=Y",
        "command a name=X oops",
        "command a name=X args=int,float",
        "command a name=X args=coords,int",
        "command a name=X setup=board",
        "command a name=X block=yes",
        "command a name=X terminator=",
        "command a name=X until=later",
        "command a name=X until=custom:",
        "command a name=X force=maybe",
        "command a name=\"X",
        "parse",
        "parse about regex=x",
        "parse r fields=a:int",
        "parse r regex=\"(a\"",
        "parse r regex=\"(a)(b)\" fields=a:int",
        "parse r regex=a fields=a:coords",
        "parse r regex=a fields=nocolon",
        // product hook before the key=value words: the built-in message wins
        "command go oops",
    };
    for (const std::string& line : lines) {
        CAPTURE(line);
        same({{"t.ext", line}});
    }
}

TEST_CASE("ep03_oracle: duplicates across files and a bad line between good ones") {
    same({{"a.ext", "command one name=ONE\ncommand two name=TWO until=bogus\nparse p regex=x\n"},
          {"b.ext", "command one name=X\nparse p regex=y\ncommand three name=T\n"}});
}

TEST_CASE("ep03_oracle: rule, layout and unknown heads are the caller's, not load errors") {
    struct Row {
        std::string line;
        bool        cliError;  // gomo-cli reports it; otherwise gomo-cli stores entries
    };
    const std::vector<Row> rows{
        {"rule   caro=8 name=\"a b\"   # trailing comment", false},
        {"layout cross_portal=1 at=7,7 ratio=0.5 on=true", false},
        {"frobnicate x=1", true},
        {"\"command\" a name=X", true},
        {"rule", true},
        {"rule caro", true},
        {"layout x=", true},
        {"layout =1", true},
    };
    for (const Row& row : rows) {
        CAPTURE(row.line);
        const Outcome a = viaCli({{"t.ext", row.line}});
        const Outcome b = viaLibrary({{"t.ext", row.line}});
        CHECK(a.errors.size() == (row.cliError ? 1U : 0U));
        CHECK(b.errors.empty());
        CHECK(b.unknownLines == std::vector<int>{1});
    }
}

TEST_CASE("ep03_oracle: intended difference, a parse rule naming a field twice") {
    const std::string line = "parse r regex=\"(a)(b)\" fields=x:int,x:int";
    const Outcome     a    = viaCli({{"t.ext", line}});
    const Outcome     b    = viaLibrary({{"t.ext", line}});
    // gomo-cli loads it; the profile model needs unique field names (checkShapeDef), so the library
    // rejects the line.
    CHECK(a.errors.empty());
    CHECK(a.defs.shapes.size() == 1);
    CHECK(b.errors == std::vector<std::string>{"t.ext:1: r: field 'x' declared twice"});
    CHECK(b.defs.shapes.empty());
}
