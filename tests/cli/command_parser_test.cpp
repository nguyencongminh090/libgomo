// CLI-02: command-line parser (planning gomo-cli, F5) and command-name completion.
#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "core/command_parser.hpp"

using namespace gomo::cli;
using gomo::BoardRule;
using gomo::Coord;
using gomo::Limits;
using gomo::OpeningRule;
using gomo::Value;
using std::chrono::milliseconds;

namespace {

CoordSpec letter(int column, int row) { return {CoordSpec::Form::Letter, column, row}; }
CoordSpec xy(int x, int y) { return {CoordSpec::Form::Xy, x, y}; }

Go go(Limits limits, bool timeGiven) { return Go{limits, timeGiven}; }

}  // namespace

TEST_CASE("cli02_parser: every F5 command parses to its action") {
    struct Row {
        std::string line;
        Action      expected;
    };
    const std::vector<Row> rows{
        {"play h8", Play{letter(7, 8)}},
        {"  play   H8  ", Play{letter(7, 8)}},
        {"play 7,7", Play{xy(7, 7)}},
        {"play best", PlayBest{}},
        {"undo", Undo{}},
        {"redo", Redo{}},
        {"new", NewGame{}},
        {"new 20 19", NewGame{BoardSize{20, 19}}},
        {"new 1024 1", NewGame{BoardSize{1024, 1}}},
        {"go", go({}, false)},
        {"go time=0", go({}, true)},
        {"go time=1500", go({.turnTime = milliseconds{1500}}, true)},
        {"go depth=10 nodes=5000000000 match=0",
         go({.maxDepth = 10, .maxNodes = 5'000'000'000}, false)},
        {"go match=60000", go({.matchTime = milliseconds{60000}}, false)},
        {"analyze h8 7,7", Analyze{{letter(7, 8), xy(7, 7)}}},
        {"stop", Stop{}},
        {"rule renju", SetRule{BoardRule::Renju, {}, {}}},
        {"rule standard opening swap2 maxmoves 200",
         SetRule{BoardRule::Standard, OpeningRule::Swap2, 200}},
        {"rule freestyle maxmoves 50 opening free",
         SetRule{BoardRule::Freestyle, OpeningRule::FreeOpen, 50}},
        {"rule renju opening swap1", SetRule{BoardRule::Renju, OpeningRule::Swap1, {}}},
        {"layout block h8", LayoutBlock{letter(7, 8)}},
        {"layout torus on", LayoutTorus{true}},
        {"layout torus off", LayoutTorus{false}},
        {"layout portal a1 7,7", LayoutPortal{letter(0, 1), xy(7, 7)}},
        {"cmd YXVCF", Cmd{"YXVCF", {}, {}, false}},
        {"cmd INFO VCTHREAD 2 --until DONE --force", Cmd{"INFO", {"VCTHREAD", "2"}, "DONE", true}},
        {"cmd X --force a", Cmd{"X", {"a"}, {}, true}},
        {R"(cmd SAY "--force" "a b")", Cmd{"SAY", {"--force", "a b"}, {}, false}},
        {"raw INFO timeout_turn 1000", Raw{"INFO timeout_turn 1000"}},
        {R"(raw MESSAGE "unterminated)", Raw{R"(MESSAGE "unterminated)"}},
        {"  raw   x  y ", Raw{"x  y "}},
        {"engine restart", EngineRestart{}},
        {"save game.txt", Save{"game.txt"}},
        {R"(load "my game.txt")", Load{"my game.txt"}},
        {"quit", Quit{}},
        {"ext rule caro 8", ExtSet{ExtTarget::Rule, "caro", Value{std::int64_t{8}}}},
        {"ext layout cross_portal true", ExtSet{ExtTarget::Layout, "cross_portal", Value{true}}},
        {"ext rule ratio 0.5", ExtSet{ExtTarget::Rule, "ratio", Value{0.5}}},
        {"ext rule ratio -2.5e1", ExtSet{ExtTarget::Rule, "ratio", Value{-25.0}}},
        {"ext layout home 3,4", ExtSet{ExtTarget::Layout, "home", Value{Coord{3, 4}}}},
        {R"(ext rule name "8")", ExtSet{ExtTarget::Rule, "name", Value{std::string{"8"}}}},
        {"ext rule name h8", ExtSet{ExtTarget::Rule, "name", Value{std::string{"h8"}}}},
        {"ext rule name nan", ExtSet{ExtTarget::Rule, "name", Value{std::string{"nan"}}}},
        {"ext rule name -inf", ExtSet{ExtTarget::Rule, "name", Value{std::string{"-inf"}}}},
        {"ext clear", ExtClear{}},
    };
    for (const Row& row : rows) {
        CAPTURE(row.line);
        const auto action = parseCommand(row.line);
        REQUIRE_MESSAGE(action.has_value(), (action ? std::string{} : action.error().text));
        CHECK(action->index() == row.expected.index());
        CHECK(*action == row.expected);
    }
}

TEST_CASE("cli02_parser: malformed input is rejected with the column of the fault") {
    struct Row {
        std::string line;
        int         column;
        std::string message;  // substring of ParseError::text
    };
    const std::vector<Row> rows{
        {"", 1, "empty command"},
        {"   ", 1, "empty command"},
        {"foo", 1, "unknown command 'foo'"},
        {"  foo 1", 3, "unknown command"},
        {R"("play" h8)", 1, "unknown command"},
        {"Play h8", 1, "unknown command"},
        {"play", 5, "missing coordinate"},
        {"analyze", 8, "missing coordinate"},
        {"play h0", 6, "bad coordinate"},
        {"play h", 6, "bad coordinate"},
        {"play 8", 6, "bad coordinate"},
        {"play -1,2", 6, "bad coordinate"},
        {"play 7,", 6, "bad coordinate"},
        {R"(play "best")", 6, "bad coordinate"},
        {R"(play "h8)", 6, "unterminated quote"},
        {"play h8 h9", 9, "unexpected 'h9'"},
        {"undo now", 6, "unexpected 'now'"},
        {"quit 1", 6, "unexpected"},
        {"new 15", 7, "missing board height"},
        {"new 0 0", 5, "board side must be 1..1024"},
        {"new 15 1025", 8, "board side"},
        {"new x 15", 5, "board side"},
        {"new 15 15 15", 11, "unexpected"},
        {"go time", 4, "expected key=value"},
        {"go time=abc", 9, "time must be milliseconds"},
        {"go time=", 9, "time must be"},
        {"go time=-5", 9, "time must be"},
        {"go match=1.5", 10, "match must be"},
        {"go depth=0", 10, "depth must be a positive integer"},
        {"go depth=99999999999", 10, "depth must be"},
        {"go nodes=1.5", 10, "nodes must be"},
        {"go nodes=99999999999999999999", 10, "nodes must be"},
        {"go foo=1", 4, "unknown go option 'foo'"},
        {"go time=1 time=2", 11, "'time' given twice"},
        {"rule", 5, "missing board rule"},
        {"rule xyz", 6, "unknown board rule 'xyz'"},
        {"rule renju opening bad", 20, "unknown opening 'bad'"},
        {"rule renju opening", 19, "missing value for opening"},
        {"rule renju maxmoves 0", 21, "maxmoves must be a positive integer"},
        {"rule renju maxmoves -3", 21, "maxmoves"},
        {"rule renju maxmoves ten", 21, "maxmoves"},
        {"rule renju foo 1", 12, "unknown rule option 'foo'"},
        {"rule renju opening swap1 opening swap2", 26, "'opening' given twice"},
        {"layout", 7, "missing layout change"},
        {"layout spin", 8, "unknown layout change"},
        {"layout block", 13, "missing coordinate"},
        {"layout block zz", 14, "bad coordinate"},
        {"layout torus", 13, "missing on or off"},
        {"layout torus maybe", 14, "expected on or off"},
        {"layout portal a1", 17, "missing portal cell"},
        {"layout portal a1 b2 c3", 21, "unexpected"},
        {"cmd", 4, "missing engine command name"},
        {"cmd --force", 5, "missing engine command name"},
        {"cmd X --until", 14, "missing token after --until"},
        {"cmd X --bogus", 7, "unknown option '--bogus'"},
        {"cmd X --force --force", 15, "'--force' given twice"},
        {"cmd X --until A --until B", 17, "'--until' given twice"},
        {"raw", 4, "missing engine line"},
        {"raw   ", 7, "missing engine line"},
        {"engine", 7, "missing engine action"},
        {"engine stop", 8, "unknown engine action 'stop'"},
        {"save", 5, "missing file name"},
        {"load a b", 8, "unexpected 'b'"},
        {"ext", 4, "missing ext change"},
        {"ext foo", 5, "unknown ext change 'foo'"},
        {"ext rule", 9, "missing extension key"},
        {"ext rule caro", 14, "missing value for caro"},
        {"ext rule a 1 2", 14, "unexpected '2'"},
        {R"(ext rule "" 1)", 10, "empty extension key"},
        {"ext clear now", 11, "unexpected 'now'"},
    };
    for (const Row& row : rows) {
        CAPTURE(row.line);
        const auto action = parseCommand(row.line);
        REQUIRE_FALSE(action.has_value());
        CAPTURE(action.error().text);
        CHECK(action.error().column == row.column);
        CHECK(action.error().text.find(row.message) != std::string::npos);
    }
}

TEST_CASE("cli02_parser: every listed command name is recognised") {
    for (std::string_view name : commandNames()) {
        CAPTURE(name);
        const auto action = parseCommand(name);
        if (!action) CHECK(action.error().text.find("unknown command") == std::string::npos);
    }
}

TEST_CASE("cli02_complete: command names complete by prefix, sorted, with extensions") {
    const std::vector<std::string> all = completeCommandName("");
    CHECK(all.size() == commandNames().size());
    CHECK(std::ranges::is_sorted(all));
    CHECK(completeCommandName("r") == std::vector<std::string>{"raw", "redo", "rule"});
    CHECK(completeCommandName("re") == std::vector<std::string>{"redo"});
    CHECK(completeCommandName("s") == std::vector<std::string>{"save", "stop"});
    CHECK(completeCommandName("l") == std::vector<std::string>{"layout", "load"});
    CHECK(completeCommandName("play") == std::vector<std::string>{"play"});
    CHECK(completeCommandName("x").empty());
    CHECK(completeCommandName("plays").empty());

    const std::vector<std::string> extra{"vcf", "info-thread", "stop"};
    CHECK(completeCommandName("", extra).size() == commandNames().size() + 2);
    CHECK(completeCommandName("v", extra) == std::vector<std::string>{"vcf"});
    CHECK(completeCommandName("i", extra) == std::vector<std::string>{"info-thread"});
    CHECK(completeCommandName("st", extra) == std::vector<std::string>{"stop"});
}
