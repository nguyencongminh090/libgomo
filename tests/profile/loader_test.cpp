// EP-03: the profile text loader (gomo/profile/loader.hpp) and the quoting tokenizer.
#include <doctest.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/profile/loader.hpp"

using namespace gomo::profile;
using gomo::Coord;
using gomo::Value;

namespace {

LoadResult loadInto(Profile& profile, std::string_view text, const LoadChecks& checks = {}) {
    return load("t.ext", text, profile, checks);
}

std::string onlyError(std::string_view text, const LoadChecks& checks = {}) {
    Profile    profile;
    LoadResult result = loadInto(profile, text, checks);
    REQUIRE(result.errors.size() == 1);
    CHECK(result.unknown.empty());
    CHECK(profile.commands.empty());
    CHECK(profile.shapes.empty());
    return result.errors.front().message();
}

}  // namespace

TEST_CASE("ep03_load: command lines become CommandDefs with every option and their source") {
    Profile    profile;
    LoadResult result =
        loadInto(profile, "command vcn name=YXVCN args=int setup=position "
                          "until=terminal|error force=yes\n"
                          "command info-thread name=\"INFO VCTHREAD\" args=int  # note\n"
                          "command vcf name=YXVCF block=position terminator=DONE "
                          "until=none\n"
                          "command forbid name=YXSHOWFORBID "
                          "until=\"custom:forbid|token:FORBID x|error\"\n"
                          "command mix name=X args=double,bool,string,coord,coords\n");
    CHECK(result.errors.empty());
    CHECK(result.unknown.empty());
    REQUIRE(profile.commands.size() == 5);
    CHECK(profile.commands[0] == CommandDef{.name          = "vcn",
                                            .head          = "YXVCN",
                                            .args          = {ArgType::Int},
                                            .setupPosition = true,
                                            .until         = Until{true, true, {}, {}},
                                            .force         = true,
                                            .source        = {"t.ext", 1}});
    CHECK(profile.commands[1].head == "INFO VCTHREAD");
    CHECK(profile.commands[1].source == Source{"t.ext", 2});
    CHECK(profile.commands[2].blockPosition);
    CHECK(profile.commands[2].terminator == "DONE");
    CHECK_FALSE(profile.commands[2].until);
    CHECK(profile.commands[3].until == Until{false, true, {"forbid"}, {"FORBID x"}});
    CHECK(profile.commands[4].args == std::vector<ArgType>{ArgType::Double, ArgType::Bool,
                                                           ArgType::String, ArgType::Coord,
                                                           ArgType::Coords});
    CHECK(profile.commandNames() ==
          std::vector<std::string>{"vcn", "info-thread", "vcf", "forbid", "mix"});
}

TEST_CASE("ep03_load: parse lines become Custom shapes tagged with their own name") {
    Profile    profile;
    LoadResult result = loadInto(profile, "# a comment\n\n   \t\n"
                                          "parse realtime regex=\"^MESSAGE REALTIME (\\w+) "
                                          "(\\d+),(\\d+)\" fields=kind:string,x:int,y:int\r\n"
                                          "parse hash regex=\"a #b\"  # the # in quotes stays\n");
    CHECK(result.errors.empty());
    REQUIRE(profile.shapes.size() == 2);
    const ShapeDef& shape = profile.shapes[0];
    CHECK(shape.name == "realtime");
    CHECK(shape.pattern == R"(^MESSAGE REALTIME (\w+) (\d+),(\d+))");
    CHECK(shape.fields ==
          std::vector<Field>{{"kind", ArgType::String}, {"x", ArgType::Int}, {"y", ArgType::Int}});
    CHECK(shape.map == EventMap{Target::Custom, "realtime", {}});
    CHECK(shape.source == Source{"t.ext", 4});
    CHECK(checkShapeDef(shape));
    CHECK(profile.shapes[1].pattern == "a #b");
    CHECK(profile.findShape("hash"));
}

TEST_CASE("ep03_load: other heads come back unread as unknown lines, never as errors") {
    Profile    profile;
    LoadResult result = loadInto(profile, "rule   caro=8 name=\"a b\"   # trailing\n"
                                          "layout x=\n"
                                          "frobnicate\n"
                                          "\"command\" vcn name=X\n");
    CHECK(result.errors.empty());
    CHECK(profile.commands.empty());
    REQUIRE(result.unknown.size() == 4);
    CHECK(result.unknown[0] ==
          UnknownLine{{"t.ext", 1},
                      {{"rule", 1, false}, {"caro=8", 8, false}, {"name=a b", 15, true}}});
    CHECK(result.unknown[1].source == Source{"t.ext", 2});
    CHECK(result.unknown[1].words.size() == 2);
    CHECK(result.unknown[2].words == std::vector<Token>{{"frobnicate", 1, false}});
    CHECK(result.unknown[3].words.front() == Token{"command", 1, true});
    // A line that does not tokenize is an error whatever its head.
    Profile    other;
    LoadResult broken = loadInto(other, "rule name=\"a b\n");
    CHECK(broken.unknown.empty());
    REQUIRE(broken.errors.size() == 1);
    CHECK(broken.errors.front().text == "unterminated quote (column 11)");
}

TEST_CASE("ep03_load: a later call appends to the same profile") {
    Profile profile;
    CHECK(load("a.ext", "command one name=ONE\nparse p regex=x\n", profile).errors.empty());
    CHECK(load("b.ext", "command two name=TWO\n", profile).errors.empty());
    CHECK(profile.commandNames() == std::vector<std::string>{"one", "two"});
    REQUIRE(profile.find("two"));
    CHECK(profile.find("two")->source == Source{"b.ext", 1});
}

TEST_CASE("ep03_load: tokenize splits words and keeps quotes, escapes and columns") {
    auto words = tokenize(R"(  say "a b"x  "q\"\\" re\w "")");
    REQUIRE(words);
    CHECK(*words == std::vector<Token>{{"say", 3, false},
                                       {"a bx", 7, true},
                                       {"q\"\\", 15, true},
                                       {"re\\w", 23, false},
                                       {"", 28, true}});
    CHECK(tokenize(R"(say "hi there)").error() == ColumnError{5, "unterminated quote"});
}

TEST_CASE("ep03_load: fieldValue types captured text") {
    CHECK(fieldValue(ArgType::Int, "-3") == Value{std::int64_t{-3}});
    CHECK(fieldValue(ArgType::Double, "0.5") == Value{0.5});
    CHECK(fieldValue(ArgType::Bool, "on") == Value{true});
    CHECK(fieldValue(ArgType::Coord, "3,4") == Value{Coord{3, 4}});
    CHECK(fieldValue(ArgType::String, "a b") == Value{std::string{"a b"}});
    CHECK_FALSE(fieldValue(ArgType::Coord, "d4"));
    CHECK_FALSE(fieldValue(ArgType::Coord, "1024,0"));
    CHECK_FALSE(fieldValue(ArgType::Int, "1.5"));
    CHECK_FALSE(fieldValue(ArgType::Coords, "1,1"));
}

TEST_CASE("ep03_errors: a bad line is reported with file and line in gomo-cli's words") {
    struct Row {
        std::string line;
        std::string message;
    };
    const std::vector<Row> rows{
        {"command", "t.ext:1: missing command name (command <name> name=<engine command> ...)"},
        {"command vcn", "t.ext:1: missing name=<engine command>"},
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
        {"command a name=X terminator=", "t.ext:1: bad terminator ''"},
        {"command a name=X until=later", "t.ext:1: bad until 'later' (none, terminal, error, "
                                         "custom:<tag>, token:<text>, joined by |)"},
        {"command a name=X force=maybe", "t.ext:1: force must be yes or no, got 'maybe'"},
        {"command a name=\"X", "t.ext:1: unterminated quote (column 16)"},
        {"parse", "t.ext:1: missing rule name (parse <name> regex=\"...\" fields=...)"},
        {"parse gomo.x regex=a",
         "t.ext:1: bad parse rule name 'gomo.x' (a letter, then letters, digits, - or _)"},
        {"parse r fields=a:int", "t.ext:1: missing regex=\"...\""},
        {"parse r regex=\"(a)(b)\" fields=a:int",
         "t.ext:1: regex has 2 capture groups but 1 fields"},
        {"parse r regex=a fields=a:coords",
         "t.ext:1: bad field 'a:coords' (name:type, type int, double, bool, coord or string)"},
        {"parse r regex=\"(a)(b)\" fields=a:int,a:int", "t.ext:1: r: field 'a' declared twice"},
    };
    for (const Row& row : rows) {
        CAPTURE(row.line);
        CHECK(onlyError(row.line) == row.message);
    }
    CHECK(onlyError("parse r regex=\"(a\"").starts_with("t.ext:1: bad regex: "));
}

TEST_CASE("ep03_errors: the library rejects no product word; a caller hook does") {
    Profile plain;
    CHECK(loadInto(plain, "command go name=X\nparse about regex=x\n").errors.empty());

    const LoadChecks checks{
        .commandName = [](std::string_view name) -> std::optional<std::string> {
            if (name == "go") return "'go' is a built-in command";
            return std::nullopt;
        },
        .shapeName = [](std::string_view name) -> std::optional<std::string> {
            if (name == "about") return "'about' is reserved";
            return std::nullopt;
        },
    };
    CHECK(onlyError("command go name=X", checks) == "t.ext:1: 'go' is a built-in command");
    CHECK(onlyError("parse about regex=x", checks) == "t.ext:1: 'about' is reserved");
    // The hook runs after the name syntax and before the key=value words.
    CHECK(onlyError("command go oops", checks) == "t.ext:1: 'go' is a built-in command");
    CHECK(onlyError("command 9go name=X", checks)
              .ends_with("bad command name '9go' (a letter, "
                         "then letters, digits, - or _)"));
    // ... and before the duplicate check: a built-in word already in the profile gets the hook
    // text.
    Profile known;
    CHECK(loadInto(known, "command go name=X\n").errors.empty());
    auto again = loadInto(known, "command go name=Y\n", checks);
    REQUIRE(again.errors.size() == 1);
    CHECK(again.errors.front().text == "'go' is a built-in command");
}

TEST_CASE("ep03_errors: a name already in the profile is rejected, the rest still loads") {
    Profile profile;
    auto    first = load("a.ext",
                         "command one name=ONE\n"
                            "command two name=TWO until=bogus\n"
                            "parse p regex=x\n",
                         profile);
    REQUIRE(first.errors.size() == 1);
    CHECK(first.errors.front().source == Source{"a.ext", 2});
    auto second =
        load("b.ext", "command one name=X\nparse p regex=y\ncommand three name=T\n", profile);
    REQUIRE(second.errors.size() == 2);
    CHECK(second.errors[0].message() == "b.ext:1: command 'one' already defined");
    CHECK(second.errors[1].message() == "b.ext:2: parse rule 'p' already defined");
    CHECK(profile.commandNames() == std::vector<std::string>{"one", "three"});
    CHECK(profile.shapes.size() == 1);
}

TEST_CASE("wkr06_profile: winrate perspective loads, validates and combines with blackView") {
    Profile def;
    CHECK(def.winratePerspective == gomo::WinratePerspective::Unknown);

    for (const auto& [text, expected] : {
             std::pair{"winrate perspective=side-to-move\n", gomo::WinratePerspective::SideToMove},
             std::pair{"winrate perspective=black\n", gomo::WinratePerspective::Black},
             std::pair{"winrate perspective=white\n", gomo::WinratePerspective::White},
             std::pair{"winrate perspective=unknown\n", gomo::WinratePerspective::Unknown},
         }) {
        Profile    p;
        LoadResult r = loadInto(p, text);
        CHECK(r.errors.empty());
        CHECK(r.unknown.empty());
        CHECK(p.winratePerspective == expected);
    }

    Profile rapfi;
    REQUIRE(loadInto(rapfi, "winrate perspective=side-to-move\n").errors.empty());
    CHECK(gomo::blackView(0.386, gomo::Side::Black, rapfi.winratePerspective) ==
          doctest::Approx(0.386));
    CHECK(gomo::blackView(0.386, gomo::Side::White, rapfi.winratePerspective) ==
          doctest::Approx(0.614));

    Profile blackOnly;
    REQUIRE(loadInto(blackOnly, "winrate perspective=black\n").errors.empty());
    CHECK(gomo::blackView(0.386, gomo::Side::White, blackOnly.winratePerspective) ==
          doctest::Approx(0.386));

    CHECK(onlyError("winrate\n") ==
          "t.ext:1: missing perspective=<side-to-move|black|white|unknown>");
    CHECK(onlyError("winrate perspective=bogus\n") ==
          "t.ext:1: bad perspective 'bogus' (side-to-move, black, white or unknown)");
    CHECK(onlyError("winrate foo=bar\n") == "t.ext:1: unknown key 'foo' (perspective, scale)");
}
