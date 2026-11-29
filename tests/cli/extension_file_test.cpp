// CLI-09: the `--ext` file format (core, table-driven), extension command parsing and completion,
// and the Gomocup wiring of its definitions (lines, regex parser, protected-line check).
#include <doctest.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "../support/search_requests.hpp"
#include "core/command_parser.hpp"
#include "core/ui_state.hpp"
#include "gomo/core/position.hpp"
#include "gomo/core/search_request.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace gomo::cli;
using namespace gomo::cli::legacy_ext;
using gomo::Coord;
using gomo::CustomEvent;
using gomo::Position;
using gomo::SearchEvent;
using gomo::SearchRequest;
using gomo::UnparsedEvent;
using gomo::Value;

namespace {

Extensions load(std::string_view text, std::vector<ExtError>* errors = nullptr) {
    Extensions ext;
    auto       found = parseExtensionFile("t.ext", text, ext);
    if (errors) *errors = std::move(found);
    return ext;
}

ExtCommandDef only(std::string_view line) {
    std::vector<ExtError> errors;
    Extensions            ext = load(line, &errors);
    REQUIRE_MESSAGE(errors.empty(), (errors.empty() ? "" : errors.front().message()));
    REQUIRE(ext.commands.size() == 1);
    return ext.commands.front();
}

}  // namespace

TEST_CASE("cli09_load: command lines become definitions with every option") {
    struct Row {
        std::string   line;
        ExtCommandDef expected;
    };
    const ExtSource        at{"t.ext", 1};
    const std::vector<Row> rows{
        {"command vcn name=YXVCN args=int setup=position until=terminal|error force=yes",
         {"vcn", "YXVCN", {ExtType::Int}, true, false, {}, ExtUntil{true, true, {}, {}}, true, at}},
        {R"(command info-thread  name="INFO VCTHREAD"  args=int   # INFO VCTHREAD 2)",
         {"info-thread", "INFO VCTHREAD", {ExtType::Int}, false, false, {}, {}, false, at}},
        {"command vcf name=YXVCF block=position terminator=DONE until=none",
         {"vcf", "YXVCF", {}, false, true, "DONE", {}, false, at}},
        {R"(command forbid name=YXSHOWFORBID until="custom:forbid|token:FORBID x|error")",
         {"forbid",
          "YXSHOWFORBID",
          {},
          false,
          false,
          {},
          ExtUntil{false, true, {"forbid"}, {"FORBID x"}},
          false,
          at}},
        {"command mix name=X args=double,bool,string,coord,coords force=no",
         {"mix",
          "X",
          {ExtType::Double, ExtType::Bool, ExtType::String, ExtType::Coord, ExtType::Coords},
          false,
          false,
          {},
          {},
          false,
          at}},
    };
    for (const Row& row : rows) {
        CAPTURE(row.line);
        CHECK(only(row.line) == row.expected);
    }
}

TEST_CASE("cli09_load: parse rules, rule and layout entries, comments and blank lines") {
    std::vector<ExtError> errors;
    const char*           text = "# a comment\n"
                                 "\n"
                                 "   \t\n"
                                 "parse realtime regex=\"^MESSAGE REALTIME (\\w+) (\\d+),(\\d+)\" "
                                 "fields=kind:string,x:int,y:int\n"
                                 "rule   caro=8 name=\"a b\"   # trailing comment\r\n"
                                 "layout cross_portal=1 at=7,7 ratio=0.5 on=true\n";
    const Extensions      ext  = load(text, &errors);
    CHECK(errors.empty());
    REQUIRE(ext.parseRules.size() == 1);
    const ExtParseRule& rule = ext.parseRules.front();
    CHECK(rule.tag == "realtime");
    CHECK(rule.pattern == R"(^MESSAGE REALTIME (\w+) (\d+),(\d+))");
    CHECK(rule.fields == std::vector<ExtField>{
                             {"kind", ExtType::String}, {"x", ExtType::Int}, {"y", ExtType::Int}});
    CHECK(rule.source == ExtSource{"t.ext", 4});
    REQUIRE(rule.regex);
    const std::vector<ExtEntry> entries{
        {ExtTarget::Rule, "caro", Value{std::int64_t{8}}, {"t.ext", 5}},
        {ExtTarget::Rule, "name", Value{std::string{"a b"}}, {"t.ext", 5}},
        {ExtTarget::Layout, "cross_portal", Value{std::int64_t{1}}, {"t.ext", 6}},
        {ExtTarget::Layout, "at", Value{Coord{7, 7}}, {"t.ext", 6}},
        {ExtTarget::Layout, "ratio", Value{0.5}, {"t.ext", 6}},
        {ExtTarget::Layout, "on", Value{true}, {"t.ext", 6}},
    };
    CHECK(ext.entries == entries);
}

TEST_CASE("cli09_malformed: each bad line is reported with file and line, the rest loads") {
    struct Row {
        std::string line;
        std::string message;
    };
    const std::vector<Row> rows{
        {"frobnicate x=1",
         "t.ext:1: unknown definition 'frobnicate' (command, parse, rule, layout)"},
        {"command", "t.ext:1: missing command name (command <name> name=<engine command> ...)"},
        {"command vcn", "t.ext:1: missing name=<engine command>"},
        {"command vcn name=\"  \"", "t.ext:1: missing name=<engine command>"},
        {"command go name=X", "t.ext:1: 'go' is a built-in command"},
        {"command 9x name=X",
         "t.ext:1: bad command name '9x' (a letter, then letters, digits, - or _)"},
        {"command a name=X color=red",
         "t.ext:1: unknown key 'color' (name, args, setup, block, terminator, until, force)"},
        {"command a name=X name=Y", "t.ext:1: 'name' given twice"},
        {"command a name=X oops", "t.ext:1: expected key=value, got 'oops'"},
        {"command a name=X args=int,float",
         "t.ext:1: unknown argument type 'float' (int, double, bool, coord, coords, string)"},
        {"command a name=X args=coords,int", "t.ext:1: 'coords' must be the last argument type"},
        {"command a name=X setup=board", "t.ext:1: setup must be 'position', got 'board'"},
        {"command a name=X block=yes", "t.ext:1: block must be 'position', got 'yes'"},
        {"command a name=X terminator=", "t.ext:1: bad terminator ''"},
        {"command a name=X until=later", "t.ext:1: bad until 'later' (none, terminal, error, "
                                         "custom:<tag>, token:<text>, joined by |)"},
        {"command a name=X until=custom:", "t.ext:1: bad until 'custom:' (none, terminal, error, "
                                           "custom:<tag>, token:<text>, joined by "
                                           "|)"},
        {"command a name=X force=maybe", "t.ext:1: force must be yes or no, got 'maybe'"},
        {"command a name=\"X", "t.ext:1: unterminated quote (column 16)"},
        {"parse", "t.ext:1: missing rule name (parse <name> regex=\"...\" fields=...)"},
        {"parse about regex=x", "t.ext:1: 'about' is reserved for the engine identification"},
        {"parse r fields=a:int", "t.ext:1: missing regex=\"...\""},
        {"parse r regex=\"(a\"", ""},  // the library's regex_error text follows "bad regex: "
        {"parse r regex=\"(a)(b)\" fields=a:int",
         "t.ext:1: regex has 2 capture groups but 1 fields"},
        {"parse r regex=a fields=a:coords",
         "t.ext:1: bad field 'a:coords' (name:type, type int, double, bool, coord or string)"},
        {"parse r regex=a fields=nocolon",
         "t.ext:1: bad field 'nocolon' (name:type, type int, double, bool, coord or string)"},
        {"rule", "t.ext:1: missing key=value"},
        {"rule caro", "t.ext:1: expected key=value, got 'caro'"},
        {"layout x=", "t.ext:1: missing value for x"},
        {"layout =1", "t.ext:1: expected key=value, got '=1'"},
    };
    for (const Row& row : rows) {
        CAPTURE(row.line);
        std::vector<ExtError> errors;
        const Extensions      ext = load(row.line, &errors);
        REQUIRE(errors.size() == 1);
        if (row.message.empty()) {
            CHECK(errors.front().message().starts_with("t.ext:1: bad regex: "));
        } else {
            CHECK(errors.front().message() == row.message);
        }
        CHECK(ext.commands.empty());
        CHECK(ext.parseRules.empty());
        CHECK(ext.entries.empty());
    }
}

TEST_CASE("cli09_malformed: a bad line is skipped, later lines and later files still load") {
    Extensions ext;
    auto       first = parseExtensionFile("a.ext",
                                          "command one name=ONE\n"
                                                "command two name=TWO until=bogus\n"
                                                "parse p regex=x\n",
                                          ext);
    REQUIRE(first.size() == 1);
    CHECK(first.front().source == ExtSource{"a.ext", 2});
    // A second file may not redefine a command or a parse rule of the first.
    auto second = parseExtensionFile(
        "b.ext", "command one name=X\nparse p regex=y\ncommand three name=T\n", ext);
    REQUIRE(second.size() == 2);
    CHECK(second[0].message() == "b.ext:1: command 'one' already defined");
    CHECK(second[1].message() == "b.ext:2: parse rule 'p' already defined");
    CHECK(ext.commandNames() == std::vector<std::string>{"one", "three"});
    REQUIRE(ext.find("three"));
    CHECK(ext.find("three")->source == ExtSource{"b.ext", 3});
    CHECK_FALSE(ext.find("two"));
}

TEST_CASE("cli09_args: typed arguments follow the definition and the board") {
    const ExtCommandDef mix = only("command mix name=X args=int,double,bool,string,coord,coords");
    auto                values = commandArgs(
        mix, std::vector<std::string>{"3", "0.5", "yes", "hi", "h8", "0,0", "o1"}, 15, 15);
    REQUIRE(values);
    CHECK(*values == std::vector<Value>{Value{std::int64_t{3}}, Value{0.5}, Value{true},
                                        Value{std::string{"hi"}}, Value{Coord{7, 7}},
                                        Value{std::vector<Coord>{{0, 0}, {14, 14}}}});

    const ExtCommandDef one = only("command vcn name=YXVCN args=int");
    struct Row {
        std::vector<std::string> args;
        std::string              error;
    };
    const std::vector<Row> rows{
        {{}, "vcn: expected 1 argument (vcn <int>)"},
        {{"1", "2"}, "vcn: expected 1 argument (vcn <int>)"},
        {{"x"}, "vcn: argument 1 must be int, got 'x'"},
    };
    for (const Row& row : rows) {
        auto refused = commandArgs(one, row.args, 15, 15);
        REQUIRE_FALSE(refused);
        CHECK(refused.error() == row.error);
    }
    const ExtCommandDef cells = only("command mark name=M args=coords");
    CHECK(commandArgs(cells, std::vector<std::string>{}, 15, 15).error() ==
          "mark: expected at least 1 argument (mark <coords>)");
    CHECK(commandArgs(cells, std::vector<std::string>{"15,0"}, 15, 15).error() ==
          "mark: 15,0 is off the board");
    CHECK(fieldValue(ExtType::Coord, "3,4") == Value{Coord{3, 4}});
    CHECK_FALSE(fieldValue(ExtType::Coord, "d4"));  // engine output is x,y only
    CHECK_FALSE(fieldValue(ExtType::Int, "1.5"));
}

TEST_CASE("cli09_parser: extension names dispatch from the command line and complete") {
    const std::vector<std::string> names{"vcn", "vcthread", "showinfo"};
    auto                           call = parseCommand(R"(vcn 3 "a b" --force)", names);
    REQUIRE(call);
    CHECK(*call == Action{ExtCall{"vcn", {"3", "a b"}, true}});
    CHECK(parseCommand("vcn --until x", names).error() ==
          ParseError{5, "unknown option '--until' (--force)"});
    // Unknown without the names; built-ins are never shadowed.
    CHECK(parseCommand("vcn 3").error() == ParseError{1, "unknown command 'vcn'"});
    CHECK(std::holds_alternative<Go>(*parseCommand("go", std::vector<std::string>{"go"})));

    CommandLine line;
    line.insert("vc");
    CHECK(line.complete(names) == std::vector<std::string>{"vcn", "vcthread"});
    CHECK(line.text() == "vc");
    line.insert("t");
    (void)line.complete(names);
    CHECK(line.text() == "vcthread ");
    line.insert("2");
    auto submitted = line.submit(names);
    REQUIRE(submitted);
    CHECK(*submitted == Action{ExtCall{"vcthread", {"2"}, false}});
}

TEST_CASE("cli09_encode: definitions become Gomocup command lines") {
    auto position = Position::create(15, 15);
    REQUIRE(position);
    REQUIRE(position->play(Coord{7, 7}));
    REQUIRE(position->play(Coord{8, 6}));
    SearchRequest         request = gomo::test::makeRequest({}, *position);
    const GomocupProtocol protocol;

    const ExtCommandDef vcthread = only(R"(command vcthread name="INFO VCTHREAD" args=int)");
    auto                plain =
        protocol.extension(toProfile(vcthread), std::vector<Value>{std::int64_t{2}}, request);
    REQUIRE(plain);
    CHECK(commandLines(*plain) == std::vector<std::string>{"INFO VCTHREAD 2"});
    CHECK(std::holds_alternative<gomo::Command::None>(plain->completion));

    const ExtCommandDef block = only("command vcf name=YXVCF block=position terminator=DONE");
    auto                lines = protocol.extension(toProfile(block), {}, request);
    REQUIRE(lines);
    CHECK(commandLines(*lines) == std::vector<std::string>{"YXVCF", "7,7,1", "8,6,2", "DONE"});

    const ExtCommandDef setup        = only("command nbest name=YXNBEST args=int setup=position");
    request.limits.turnTime          = std::chrono::milliseconds{1000};
    request.rules.extensions["caro"] = std::int64_t{8};
    auto set = protocol.extension(toProfile(setup), std::vector<Value>{std::int64_t{3}}, request);
    REQUIRE(set);
    CHECK(commandLines(*set) == std::vector<std::string>{"START 15", "INFO rule 0",
                                                         "INFO timeout_turn 1000", "INFO caro 8",
                                                         "YXBOARD", "7,7,1", "8,6,2", "DONE",
                                                         "YXNBEST 3"});
}

TEST_CASE("cli09_rules: parse rules give CustomEvents and never claim Gomocup lines") {
    std::vector<ExtError> errors;
    Extensions ext = load("parse realtime regex=\"^MESSAGE REALTIME (\\w+) (\\d+),(\\d+)\" "
                          "fields=kind:string,x:int,y:int\n"
                          "parse threads regex=\"^MESSAGE INFO MAX_THREAD_NUM (\\d+)$\" "
                          "fields=n:int\n"
                          "parse moves regex=\"^\\d+,\\d+$\"\n"
                          "parse any regex=\"ERROR\"\n"
                          "parse swap regex=\"^SW\"\n"
                          "parse about2 regex=\"^name=\"\n",
                          &errors);
    REQUIRE(errors.empty());
    REQUIRE(ext.parseRules.size() == 6);
    const auto rejected = checkGomocupParseRules(ext.parseRules);
    REQUIRE(rejected.size() == 4);
    CHECK(rejected[0].message() ==
          "t.ext:3: parse rule 'moves' matches the Gomocup line '7,7' (a rule may not claim "
          "moves, SWAP, ERROR or the ABOUT reply)");
    CHECK(rejected[1].source.line == 4);
    CHECK(rejected[2].source.line == 5);
    CHECK(rejected[3].source.line == 6);
    REQUIRE(ext.parseRules.size() == 2);

    const auto parser = gomocupLineParser(extensionLineParser(ext.parseRules));
    CHECK(parser("MESSAGE REALTIME BEST 7,8") ==
          SearchEvent{CustomEvent{
              "realtime",
              {{"kind", std::string{"BEST"}}, {"x", std::int64_t{7}}, {"y", std::int64_t{8}}}}});
    CHECK(parser("MESSAGE INFO MAX_THREAD_NUM 256") ==
          SearchEvent{CustomEvent{"threads", {{"n", std::int64_t{256}}}}});
    // Not matched (a field that does not fit is no match) and the built-in parsers still run.
    CHECK(std::holds_alternative<gomo::MessageEvent>(parser("MESSAGE INFO MAX_THREAD_NUM x")));
    CHECK(std::holds_alternative<gomo::BestMoveEvent>(parser("7,7")));
    CHECK(std::holds_alternative<CustomEvent>(parser(R"(name="fake", version="1")")));
    CHECK(std::get<CustomEvent>(parser(R"(name="fake", version="1")")).tag == "about");
    CHECK_FALSE(extensionLineParser({}));
}

TEST_CASE("cli09_rules: a rule that slipped past the probes still cannot claim a move line") {
    // `^1\d,` misses every probe (7,7 0,0 14,14 19,19) but matches 12,3 at run time.
    Extensions ext = load("parse sly regex=\"^1[0-25-8],\"\n");
    REQUIRE(ext.parseRules.size() == 1);
    CHECK(checkGomocupParseRules(ext.parseRules).empty());
    const auto parser = gomocupLineParser(extensionLineParser(ext.parseRules));
    CHECK(std::holds_alternative<gomo::BestMoveEvent>(parser("12,3")));
    CHECK(std::holds_alternative<CustomEvent>(parser("12,3 is not a move")));
}

TEST_CASE("cli09_threads: copies of the extension parser run on several threads at once") {
    Extensions               ext    = load("parse n regex=\"^MESSAGE N (\\d+)$\" fields=n:int\n");
    const auto               parser = extensionLineParser(ext.parseRules);
    std::atomic<int>         hits{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([copy = parser, &hits, t] {
            for (int i = 0; i < 200; ++i) {
                const auto  event  = copy("MESSAGE N " + std::to_string(t * 1000 + i));
                const auto* custom = std::get_if<CustomEvent>(&event);
                if (custom && custom->fields.front().second == Value{std::int64_t{t * 1000 + i}}) {
                    ++hits;
                }
            }
        });
    }
    for (auto& thread : threads) thread.join();
    CHECK(hits.load() == 800);
}

TEST_CASE("cli09_load: the sample rapfi.ext loads without an error") {
    const std::string path =
        std::string{GOMO_FIXTURE_DIR} + "/../../../apps/gomo-cli/examples/rapfi.ext";
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    const std::string     text{std::istreambuf_iterator<char>{in}, {}};
    Extensions            ext;
    std::vector<ExtError> errors = parseExtensionFile("rapfi.ext", text, ext);
    for (auto& e : checkGomocupParseRules(ext.parseRules)) errors.push_back(e);
    CHECK_MESSAGE(errors.empty(), (errors.empty() ? "" : errors.front().message()));
    CHECK(ext.find("showinfo"));
    CHECK_FALSE(ext.find("showinfo")->until);  // a None command (owner decision 2026-11-28)
    CHECK(ext.parseRules.size() == 5);
    CHECK(ext.entries.size() == 1);
}
