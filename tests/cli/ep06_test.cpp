// EP-06: gomo-cli on the library profile against the frozen pre-EP-06 copy (tests/cli/legacy).
// ep06_loader: loadExtensionFile against parseExtensionFile, and commandArgs against the old one.
// ep06_wiring: GomocupProtocol::extension, gomocupExtensionParser and dropGomocupTerminalShapes
// against the old builder, parser and load check. Intended differences are explicit rows.
#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../support/search_requests.hpp"
#include "core/extension_file.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"
#include "wiring/gomocup_protocol.hpp"

namespace cli     = gomo::cli;
namespace old     = gomo::cli::legacy_ext;
namespace profile = gomo::profile;
using gomo::Coord;
using gomo::Value;

namespace {

using Files = std::vector<std::pair<std::string, std::string>>;

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE_MESSAGE(in, path);
    return std::string{std::istreambuf_iterator<char>{in}, {}};
}

std::string repoFile(const std::string& relative) {
    return readFile(std::string{GOMO_FIXTURE_DIR} + "/../../../" + relative);
}

// rapfi.ext, then the ep06_batch fixtures in the order gomo-cli loads them there.
Files batchFiles() {
    return {{"rapfi.ext", repoFile("apps/gomo-cli/examples/rapfi.ext")},
            {"good.ext", repoFile("tests/fixtures/ep06/good.ext")},
            {"bad.ext", repoFile("tests/fixtures/ep06/bad.ext")}};
}

struct Loaded {
    old::Extensions          legacy;
    cli::Extensions          app;
    std::vector<std::string> legacyErrors;
    std::vector<std::string> appErrors;
};

Loaded loadBoth(const Files& files) {
    Loaded out;
    for (const auto& [file, text] : files) {
        for (const auto& e : old::parseExtensionFile(file, text, out.legacy)) {
            out.legacyErrors.push_back(e.message());
        }
        for (const auto& e : cli::loadExtensionFile(file, text, out.app)) {
            out.appErrors.push_back(e.message());
        }
    }
    return out;
}

// Intended difference (EP-10 follow-up): the unknown-head hint names every head gomo-cli reads.
std::string newHint(std::string message) {
    const std::string from = "(command, parse, rule, layout)";
    if (const auto at = message.find(from); at != std::string::npos) {
        message.replace(at, from.size(), "(command, parse, frame, map, doc, rule, layout)");
    }
    return message;
}

// Same definitions, entries and messages (old unknown-head hint updated), in the same order.
void same(const Files& files) {
    Loaded     both   = loadBoth(files);
    const auto legacy = old::toProfile(both.legacy);
    for (std::string& message : both.legacyErrors) message = newHint(std::move(message));
    CHECK(both.appErrors == both.legacyErrors);
    CHECK(both.app.profile.commands == legacy.commands);
    CHECK(both.app.profile.shapes == legacy.shapes);
    REQUIRE(both.app.entries.size() == both.legacy.entries.size());
    for (std::size_t i = 0; i < both.app.entries.size(); ++i) {
        const auto& a = both.app.entries[i];
        const auto& b = both.legacy.entries[i];
        CHECK(a.target == b.target);
        CHECK(a.key == b.key);
        CHECK(a.value == b.value);
        CHECK(a.source == profile::Source{b.source.file, b.source.line});
    }
}

// One valid argument per type, as commandArgs gives it.
std::vector<Value> argsFor(const profile::CommandDef& def) {
    std::vector<Value> args;
    for (profile::ArgType t : def.args) {
        switch (t) {
        case profile::ArgType::Int: args.emplace_back(std::int64_t{2}); break;
        case profile::ArgType::Double: args.emplace_back(1.5); break;
        case profile::ArgType::Bool: args.emplace_back(true); break;
        case profile::ArgType::String: args.emplace_back(std::string{"two words"}); break;
        case profile::ArgType::Coord: args.emplace_back(Coord{3, 4}); break;
        case profile::ArgType::Coords: args.emplace_back(std::vector<Coord>{{1, 2}, {5, 6}}); break;
        case profile::ArgType::Score: FAIL("score is an output field type"); break;
        }
    }
    return args;
}

gomo::Position position(int width, int height, gomo::BoardLayout layout, bool moves) {
    auto p = gomo::Position::create(width, height, std::move(layout));
    REQUIRE(p);
    if (moves) {
        REQUIRE(p->play({7, 7}));
        REQUIRE(p->play({8, 7}));
        REQUIRE(p->play({7, 8}));
    }
    return *p;
}

std::vector<gomo::SearchRequest> requests() {
    gomo::BoardLayout walls;
    walls.blocked          = {Coord{0, 0}, Coord{9, 9}};
    gomo::BoardLayout full = walls;
    full.torus             = true;
    full.portals           = {{Coord{1, 1}, Coord{12, 9}}};
    full.extensions.emplace("caro_gap", std::int64_t{2});
    gomo::Rules plain;
    gomo::Rules extended;
    extended.extensions.emplace("caro", true);
    extended.maxMoves = 100;
    gomo::Rules noId;
    noId.board   = gomo::BoardRule::Renju;
    noId.opening = gomo::OpeningRule::Swap2;
    const gomo::Limits limits{.turnTime = std::chrono::milliseconds{5000}, .maxDepth = 12};
    std::vector<gomo::SearchRequest> out;
    for (const auto& [w, h] : {std::pair{15, 15}, std::pair{15, 10}}) {
        for (bool moves : {false, true}) {
            for (const auto& layout : {gomo::BoardLayout{}, walls, full}) {
                for (const auto& rules : {plain, extended, noId}) {
                    out.push_back(
                        gomo::test::makeRequest(rules, position(w, h, layout, moves), limits));
                }
            }
        }
    }
    return out;
}

// Engine lines for the parsers: replies the rule files name, Gomocup lines no rule may claim.
const std::vector<std::string> kLines{
    "MESSAGE INFO MAX_THREAD_NUM 256",
    "MESSAGE INFO MAX_HASH_SIZE 1024",
    "MESSAGE INFO MAX_THREAD_NUM x",
    "MESSAGE Transposition table full: 12.5%",
    "MESSAGE Transposition table full: x%",
    "MESSAGE VCN Mode enabled: VCF",
    "FORBID 07070808.",
    "FORBID .",
    "FORBID 0707",
    "said ok 3",
    "said ok x",
    "hi there",
    "7,7",
    "12,3",
    "SWAP",
    "ERROR Unknown command: YXQ",
    R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")",
    R"(name="fake", version="1")",
    "MESSAGE depth 3",
    "",
};

}  // namespace

TEST_CASE("ep06_loader the batch files load the same as with the old loader") {
    same(batchFiles());
    // Each file alone too, so a duplicate across files is not the only reason a line fails.
    for (const auto& file : batchFiles()) {
        CAPTURE(file.first);
        same({file});
    }
}

TEST_CASE("ep06_loader the CLI-09 rows load the same, one file per row") {
    const std::vector<std::string> rows{
        "command vcn name=YXVCN args=int setup=position until=terminal|error force=yes",
        R"(command info-thread  name="INFO VCTHREAD"  args=int   # INFO VCTHREAD 2)",
        "command vcf name=YXVCF block=position terminator=DONE until=none",
        R"(command forbid name=YXSHOWFORBID until="custom:forbid|token:FORBID x|error")",
        "command mix name=X args=double,bool,string,coord,coords force=no",
        "# a comment\n\n   \t\nparse realtime regex=\"^MESSAGE REALTIME (\\w+) (\\d+),(\\d+)\" "
        "fields=kind:string,x:int,y:int\r\n",
        "command",
        "command vcn",
        "command vcn name=\"  \"",
        "command go name=X",
        "command a name=X color=red",
        "command a name=X until=custom:",
        "command a name=\"X",
        "command go oops",
        "parse",
        "parse about regex=x",
        "parse r regex=\"(a\"",
        "parse r regex=a fields=a:coords",
        "rule   caro=8 name=\"a b\"   # trailing comment",
        "layout cross_portal=1 at=7,7 ratio=0.5 on=true",
        "rule caro=8 bad",
        "frobnicate x=1",
        "\"command\" a name=X",
        "\"rule\" a=1",
        "rule",
        "rule caro",
        "layout x=",
        "layout =1",
        "layout x=\"\"",
        "rule \"a b\"=1",
        "rule a=\"unterminated",
        // Errors from the loader and from the entries interleave by line.
        "rule a=\ncommand go name=X\nlayout b\nparse about regex=x\nbogus\ncommand ok name=OK",
    };
    for (const std::string& row : rows) {
        CAPTURE(row);
        same({{"t.ext", row}});
    }
}

TEST_CASE("ep06_loader intended difference, a parse rule naming a field twice") {
    // EP-03: the profile model needs unique field names, so gomo-cli now rejects the line.
    const Loaded both = loadBoth({{"t.ext", "parse r regex=\"(a)(b)\" fields=x:int,x:int"}});
    CHECK(both.legacyErrors.empty());
    CHECK(both.appErrors == std::vector<std::string>{"t.ext:1: r: field 'x' declared twice"});
    CHECK(both.app.profile.shapes.empty());
}

TEST_CASE("ep06_loader commandArgs types the same arguments and gives the same errors") {
    const std::vector<std::string> defs{
        "command mix name=X args=int,double,bool,string,coord,coords",
        "command one name=X args=int",
        "command none name=X",
        "command cells name=X args=coords",
        "command pair name=X args=coord,string",
    };
    const std::vector<std::vector<std::string>> argLists{
        {},
        {"3"},
        {"x"},
        {"3", "4"},
        {"-1", "2.5", "yes", "w", "h8", "1,2"},
        {"3", "2.5", "on", "w", "0,0", "a1", "o15", "14,14"},
        {"3", "2.5", "maybe", "w", "h8", "1,2"},
        {"3", "x", "yes", "w", "h8", "1,2"},
        {"3", "2.5", "yes", "w", "z99", "1,2"},
        {"3", "2.5", "yes", "w", "h8", "15,0"},
        {"3", "2.5", "yes", "w", "h8"},
        {"h8"},
        {"h8", "a b"},
        {"7,7", "x"},
        {"p1"},
        {"a16"},
        {"9223372036854775808"},
    };
    for (const std::string& line : defs) {
        old::Extensions legacy;
        REQUIRE(old::parseExtensionFile("t.ext", line, legacy).empty());
        cli::Extensions app;
        REQUIRE(cli::loadExtensionFile("t.ext", line, app).empty());
        const auto& legacyDef = legacy.commands.front();
        const auto& appDef    = app.profile.commands.front();
        for (const auto& args : argLists) {
            for (const auto& [w, h] : {std::pair{15, 15}, std::pair{15, 10}}) {
                CAPTURE(line);
                CAPTURE(args.size());
                CAPTURE(h);
                const auto a = old::commandArgs(legacyDef, args, w, h);
                const auto b = cli::commandArgs(appDef, args, w, h);
                REQUIRE(a.has_value() == b.has_value());
                if (a) {
                    CHECK(*b == *a);
                } else {
                    CHECK(b.error() == a.error());
                }
            }
        }
    }
}

TEST_CASE("ep06_wiring extension commands put the same lines on the wire as before") {
    const cli::GomocupProtocol protocol;
    const auto                 reqs  = requests();
    const Files                files = batchFiles();
    const Loaded               both  = loadBoth(files);
    REQUIRE(both.app.profile.commands.size() == both.legacy.commands.size());
    REQUIRE(both.app.profile.commands.size() > 10);
    for (std::size_t i = 0; i < both.app.profile.commands.size(); ++i) {
        const auto& appDef    = both.app.profile.commands[i];
        const auto& legacyDef = both.legacy.commands[i];
        const auto  args      = argsFor(appDef);
        for (const auto& req : reqs) {
            CAPTURE(appDef.name);
            CAPTURE(req.position.width());
            CAPTURE(req.position.height());
            CAPTURE(req.position.moves().size());
            CAPTURE(req.position.layout().blocked.size());
            CAPTURE(req.rules.extensions.size());
            const auto a = old::gomocupExtension(legacyDef, args, req);
            const auto b = protocol.extension(appDef, args, req);
            REQUIRE(a.has_value() == b.has_value());
            if (a) {
                CHECK(gomo::commandLines(*b) == gomo::commandLines(*a));
                CHECK(std::holds_alternative<gomo::Command::None>(b->completion));
            } else {
                CHECK(b.error() == a.error());
            }
        }
    }
}

TEST_CASE("ep06_wiring intended difference, arguments that do not fit the definition") {
    // The old builder formatted any values; encode::profileCommand checks them against def.args.
    // Session types them with commandArgs first, so only a String row below reaches it.
    const cli::GomocupProtocol protocol;
    const auto                 req = requests().front();
    old::Extensions            legacy;
    REQUIRE(old::parseExtensionFile("t.ext", "command vct name=\"INFO VCTHREAD\"", legacy).empty());
    const std::vector<Value> args{std::int64_t{4}};
    CHECK(old::gomocupExtension(legacy.commands.front(), args, req).has_value());
    CHECK(protocol.extension(old::toProfile(legacy.commands.front()), args, req).error() ==
          gomo::EngineError::Unsupported);
}

TEST_CASE("ep06_wiring intended difference, a String argument with a control character") {
    // The command-line tokenizer keeps a tab inside quotes and any other control byte or DEL, and
    // commandArgs passes the String on; the old builder put it on the wire, encode::profileCommand
    // refuses it (it could start a new line), so Session reports Unsupported and sends nothing.
    const cli::GomocupProtocol protocol;
    const auto                 req  = requests().front();
    const std::string          line = "command echo name=ECHO args=string";
    old::Extensions            legacy;
    REQUIRE(old::parseExtensionFile("t.ext", line, legacy).empty());
    cli::Extensions app;
    REQUIRE(cli::loadExtensionFile("t.ext", line, app).empty());
    for (const std::string& word : std::vector<std::string>{"a\tb",
                                                            "a\x01"
                                                            "b",
                                                            "a\x7f"}) {
        CAPTURE(word);
        const std::vector<std::string> words{word};
        const auto                     a = old::commandArgs(legacy.commands.front(), words, 15, 15);
        const auto b = cli::commandArgs(app.profile.commands.front(), words, 15, 15);
        REQUIRE(a);
        REQUIRE(b);
        CHECK(*b == *a);
        CHECK(old::gomocupExtension(legacy.commands.front(), *a, req).has_value());
        const auto built = protocol.extension(app.profile.commands.front(), *b, req);
        CHECK(built.error() == gomo::EngineError::Unsupported);
    }
}

TEST_CASE("ep06_wiring the parse rules are dropped and matched the same as before") {
    const std::string  rules = "parse moves regex=\"^\\d+,\\d+$\"\n"
                               "parse any regex=\"ERROR\"\n"
                               "parse swap regex=\"^SW\"\n"
                               "parse about2 regex=\"^name=\"\n"
                               "parse sly regex=\"^1[0-25-8],\"\n"
                               "parse depth regex=\"^MESSAGE depth (\\d+)$\" fields=d:int\n"
                               "parse all regex=\".\"\n";
    std::vector<Files> sets{batchFiles(), {{"t.ext", rules}}};
    for (auto& files : sets) {
        Loaded                   both = loadBoth(files);
        std::vector<std::string> legacyDropped;
        std::vector<std::string> appDropped;
        for (const auto& e : old::checkGomocupParseRules(both.legacy.parseRules)) {
            legacyDropped.push_back(e.message());
        }
        for (const auto& e : gomo::dropGomocupTerminalShapes(both.app.profile)) {
            appDropped.push_back(e.message());
        }
        CHECK(appDropped == legacyDropped);
        CHECK(both.app.profile.shapes == old::toProfile(both.legacy).shapes);

        const auto legacyParser =
            cli::gomocupLineParser(old::extensionLineParser(both.legacy.parseRules));
        auto appExtra = cli::gomocupExtensionParser(both.app.profile);
        REQUIRE(appExtra.has_value());
        const auto appParser = cli::gomocupLineParser(*appExtra);
        for (const auto& line : kLines) {
            CAPTURE(line);
            CHECK(appParser(line) == legacyParser(line));
        }
    }
    CHECK_FALSE(*cli::gomocupExtensionParser(profile::Profile{}));
}
