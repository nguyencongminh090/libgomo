// EP-07: the `frame`, `map` and `doc` loader heads (gomo/profile/loader.hpp) and profile frames
// compiled for a Framer (gomo/profile/frames.hpp).
#include "gomo/profile/frames.hpp"

#include <doctest.h>

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "gomo/parse/frame.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/shapes.hpp"

using namespace gomo;
using namespace gomo::profile;

namespace {

LoadResult loadInto(Profile& profile, std::string_view text, const LoadChecks& checks = {}) {
    return load("t.ext", text, profile, checks);
}

// Loads `setup` (which must load cleanly), then `line` as line 1 of u.ext, which must fail once;
// returns the message and checks the profile did not change.
std::string failOn(std::string_view setup, std::string_view line, const LoadChecks& checks = {}) {
    Profile profile;
    REQUIRE(loadInto(profile, setup, checks).errors.empty());
    const Profile before = profile;
    LoadResult    result = load("u.ext", line, profile, checks);
    REQUIRE(result.errors.size() == 1);
    CHECK(result.unknown.empty());
    CHECK(profile.commands == before.commands);
    CHECK(profile.shapes == before.shapes);
    CHECK(profile.frames == before.frames);
    return result.errors.front().message();
}

LoadChecks rejectAbout() {
    return LoadChecks{.commandName = {},
                      .shapeName   = [](std::string_view name) -> std::optional<std::string> {
                          if (name == "about") return "'about' is reserved";
                          return std::nullopt;
                      }};
}

parse::Framer framerOf(const Profile& profile) {
    auto kinds = userFrames(profile);
    REQUIRE(kinds.has_value());
    parse::Framer framer;
    for (auto& kind : *kinds) REQUIRE(framer.add(std::move(kind)).has_value());
    return framer;
}

// Feeds `lines` and returns the event of each frame that closed, through its profile frame.
std::vector<SearchEvent> frameEvents(const Profile& profile, std::vector<std::string> lines) {
    parse::Framer            framer = framerOf(profile);
    std::vector<SearchEvent> events;
    for (const std::string& line : lines) {
        parse::FrameStep step = framer.feed(line);
        if (step.role == parse::FrameRole::Close) {
            REQUIRE(step.ended.has_value());
            events.push_back(frameEvent(profile.frames.at(step.ended->kind), *step.ended));
        }
    }
    return events;
}

CustomEvent frameCustom(std::string tag, std::string open, std::string lines, std::string close) {
    return CustomEvent{std::move(tag),
                       {{"open", Value{std::move(open)}},
                        {"lines", Value{std::move(lines)}},
                        {"close", Value{std::move(close)}}}};
}

}  // namespace

TEST_CASE("wkr07_fields captures open, body and close in declaration order") {
    Profile    profile;
    const auto result = loadInto(profile, R"ext(
frame report open="^BEGIN [0-9]+$" close="^END .+$"
field index regex="^BEGIN (\d+)$" type=int
field eval regex="^EVAL (\S+)$" type=score
field moves regex="^PV (.*)$" type=coords
field label regex="^END (.+)$" type=string
field absent regex="^ABSENT (\d+)$" type=int
map report custom:analysis h=open b=lines f=close rank=index s=eval pv=moves l=label m=absent
)ext");
    REQUIRE(result.errors.empty());
    REQUIRE(result.unknown.empty());
    const std::vector<std::string> lines{"BEGIN 2",      "EVAL bad",   "EVAL +M*", "EVAL -M2",
                                         "PV 4,5 wrong", "PV 4,5 6,7", "END done"};
    const auto                     events = frameEvents(profile, lines);
    REQUIRE(events.size() == 1);
    CHECK(events[0] == SearchEvent{CustomEvent{"analysis",
                                               {{"h", std::string{"BEGIN 2"}},
                                                {"b", std::string{"EVAL bad\nEVAL +M*\nEVAL -M2\n"
                                                                  "PV 4,5 wrong\nPV 4,5 6,7"}},
                                                {"f", std::string{"END done"}},
                                                {"rank", std::int64_t{2}},
                                                {"s", Score{Score::Kind::MateUnknown, 0}},
                                                {"pv", std::vector<Coord>{{4, 5}, {6, 7}}},
                                                {"l", std::string{"done"}}}}});
}

TEST_CASE("wkr07_validation rejects invalid field rules at their source and keeps loading") {
    Profile    profile;
    const auto result = loadInto(profile, R"ext(field orphan regex="(x)" type=string
frame report open=^BEGIN close=^END
field badRegex regex="(" type=string
field noGroup regex=x type=string
field tooMany regex="(x)(y)" type=string
field badType regex="(x)" type=wat
field lines regex="(x)" type=string
field count regex="^N (\d+)$" type=int
field count regex="(x)" type=string
map report info depth=count
field late regex="(x)" type=string
)ext");
    REQUIRE(result.unknown.empty());
    REQUIRE(result.errors.size() == 8);
    const std::pair<int, std::string_view> errors[] = {
        {1, "field must follow"},         {3, "bad regex"},
        {4, "exactly one capture group"}, {5, "exactly one capture group"},
        {6, "bad field type 'wat'"},      {7, "already has field 'lines'"},
        {9, "already has field 'count'"}, {11, "field must follow"}};
    for (std::size_t i = 0; i < result.errors.size(); ++i) {
        CHECK(result.errors[i].source == Source{"t.ext", errors[i].first});
        CHECK(result.errors[i].text.contains(errors[i].second));
    }
    REQUIRE(profile.frames.size() == 1);
    REQUIRE(profile.frames[0].fields.size() == 1);
    const auto events = frameEvents(profile, {"BEGIN", "N 42", "END"});
    REQUIRE(events.size() == 1);
    CHECK(std::get<InfoEvent>(events[0]).depth == 42);
    profile.frames[0].fields[0].pattern = "(";
    const auto mapper                   = compileFrameMapper(profile.frames[0]);
    REQUIRE_FALSE(mapper.has_value());
    CHECK(mapper.error().starts_with("report: field 'count': bad regex"));
}

TEST_CASE("wkr07_info maps zero-based index, typed score, PV count and scaled rate") {
    Profile    profile;
    const auto result = loadInto(profile, R"ext(
winrate perspective=unknown scale=100
frame report open=^BEGIN close=^END
field id regex="^BEGIN (\S+)$" type=int
field s regex="^S (\S+)$" type=score
field n regex="^N (\S+)$" type=int
field w regex="^W (\S+)$" type=double
map report info pvCount=n score=s candidate.score=s candidate.index=id candidate.winrate=w
)ext");
    REQUIRE(result.errors.empty());
    REQUIRE(profile.frames.size() == 1);
    const auto mapper = compileFrameMapper(profile.frames[0], profile.winrateScale);
    REQUIRE(mapper.has_value());
    const parse::Frame frame{.open = "BEGIN 0", .body = {"S -M*", "N 2", "W 42.5"}, .close = "END"};
    const auto         info = std::get<InfoEvent>((*mapper)(frame));
    REQUIRE(info.candidates.size() == 1);
    CHECK(info.pvCount == 2);
    CHECK(info.score == Score{Score::Kind::MatedUnknown, 0});
    CHECK(info.candidates[0].score == info.score);
    CHECK(info.candidates[0].rank == 1);
    CHECK(info.candidates[0].winrate == 0.425);

    const parse::Frame malformed{
        .open = "BEGIN 2147483647", .body = {"N 0", "W 100.1"}, .close = "END"};
    CHECK((*mapper)(malformed) == SearchEvent{InfoEvent{}});
    const auto error = loadInto(profile, "winrate perspective=white scale=0\n");
    REQUIRE(error.errors.size() == 1);
    CHECK(profile.winrateScale == 100);
    CHECK(profile.winratePerspective == WinratePerspective::Unknown);
}

TEST_CASE("ep07_frame frame lines become FrameDefs with their source") {
    Profile    profile;
    LoadResult result =
        loadInto(profile, "# a comment\n"
                          "frame forbid open=\"^FORBID BEGIN$\" close=^DONE$\n"
                          "frame pv open=^PV body=\"^\\d+,\\d+$\" close=^END$  # note\n");
    CHECK(result.errors.empty());
    CHECK(result.unknown.empty());
    REQUIRE(profile.frames.size() == 2);
    CHECK(profile.frames[0] == FrameDef{.name   = "forbid",
                                        .open   = "^FORBID BEGIN$",
                                        .close  = "^DONE$",
                                        .body   = std::nullopt,
                                        .map    = EventMap{Target::Custom, "forbid", {}},
                                        .source = {"t.ext", 2}});
    CHECK(profile.frames[1].body == std::optional<std::string>{"^\\d+,\\d+$"});
    CHECK(profile.frames[1].source == Source{"t.ext", 3});
    CHECK(profile.findFrame("pv") == &profile.frames[1]);
    CHECK(profile.findFrame("nope") == nullptr);
    CHECK(profile.shapes.empty());
}

TEST_CASE("ep07_frame a bad frame line is reported with its line and the rest loads") {
    Profile    profile;
    LoadResult result = loadInto(profile, "frame\n"
                                          "frame good open=^A close=^B\n"
                                          "frame good open=^A close=^B\n");
    REQUIRE(result.errors.size() == 2);
    CHECK(result.errors[0].message() ==
          "t.ext:1: missing frame name (frame <name> open=\"...\" close=\"...\" [body=\"...\"])");
    CHECK(result.errors[1].message() == "t.ext:3: frame 'good' already defined");
    CHECK(profile.frames.size() == 1);

    CHECK(failOn("", "frame 9x open=^A close=^B") ==
          "u.ext:1: bad frame name '9x' (a letter, then letters, digits, - or _)");
    CHECK(failOn("", "frame open=^A close=^B") ==
          "u.ext:1: missing frame name (frame <name> open=\"...\" close=\"...\" [body=\"...\"])");
    CHECK(failOn("", "frame about open=^A close=^B", rejectAbout()) ==
          "u.ext:1: 'about' is reserved");
    CHECK(failOn("parse r regex=^R", "frame r open=^A close=^B") ==
          "u.ext:1: 'r' is already a parse rule name");
    CHECK(failOn("frame f open=^A close=^B", "parse f regex=^R") ==
          "u.ext:1: 'f' is already a frame name");
    CHECK(failOn("", "frame f close=^B") == "u.ext:1: missing open=\"...\"");
    CHECK(failOn("", "frame f open=^A") == "u.ext:1: missing close=\"...\"");
    CHECK(failOn("", "frame f open=^A close=^B body=\"\"") == "u.ext:1: empty body=\"...\"");
    CHECK(failOn("", "frame f open=^A close=^B tag=x") ==
          "u.ext:1: unknown key 'tag' (open, close, body)");
    CHECK(failOn("", "frame f open=( close=^B").starts_with("u.ext:1: bad open regex: "));
    CHECK(failOn("", "frame f open=^A close=[").starts_with("u.ext:1: bad close regex: "));
    CHECK(failOn("", "frame f open=^A close=^B body=(").starts_with("u.ext:1: bad body regex: "));
}

TEST_CASE("ep07_frame a complete frame becomes CustomEvent{name, open, lines, close}") {
    Profile profile;
    REQUIRE(loadInto(profile, "frame forbid open=^FORBID close=^DONE$\n"
                              "frame pv open=^PV body=\"^\\d+,\\d+$\" close=^END$\n")
                .errors.empty());
    const auto events = frameEvents(profile, {"FORBID", "0707", "0808", "DONE", "noise", "PV start",
                                              "1,2", "chatter", "3,4", "END", "FORBID", "DONE"});
    REQUIRE(events.size() == 3);
    CHECK(events[0] == SearchEvent{frameCustom("forbid", "FORBID", "0707\n0808", "DONE")});
    // `chatter` fails the body test: it stays outside the frame and is not in `lines`.
    CHECK(events[1] == SearchEvent{frameCustom("pv", "PV start", "1,2\n3,4", "END")});
    CHECK(events[2] == SearchEvent{frameCustom("forbid", "FORBID", "", "DONE")});
}

TEST_CASE("ep07_frame userFrames names kinds after the frames, in profile order") {
    Profile profile;
    REQUIRE(
        loadInto(profile, "frame a open=^A close=^Z\nframe b open=^B close=^Z\n").errors.empty());
    auto kinds = userFrames(profile);
    REQUIRE(kinds.has_value());
    REQUIRE(kinds->size() == 2);
    CHECK((*kinds)[0].name == "a");
    CHECK((*kinds)[1].name == "b");
    CHECK((*kinds)[0].open.test("A1"));
    CHECK_FALSE((*kinds)[0].open.test("B1"));
    CHECK((*kinds)[0].body.size() == 1);
    CHECK((*kinds)[0].body[0].test("anything"));
}

TEST_CASE("ep07_frame a bad hand-built FrameDef is an error naming it, never an exception") {
    const auto error = [](FrameDef def) {
        Profile profile;
        profile.frames.push_back(FrameDef{.name = "ok", .open = "^A", .close = "^B"});
        profile.frames.back().map = EventMap{Target::Custom, "ok", {}};
        profile.frames.push_back(std::move(def));
        std::expected<std::vector<parse::FrameKind>, std::string> kinds;
        CHECK_NOTHROW(kinds = userFrames(profile));
        REQUIRE_FALSE(kinds.has_value());
        return kinds.error();
    };
    const EventMap custom{Target::Custom, "f", {}};
    CHECK(error(FrameDef{.name = "", .open = "^A", .close = "^B", .map = custom}) ==
          "frame has no name");
    CHECK(error(FrameDef{.name = "f", .open = "", .close = "^B", .map = custom}) ==
          "f: frame has no open pattern");
    CHECK(error(FrameDef{.name = "f", .open = "^A", .close = "", .map = custom}) ==
          "f: frame has no close pattern");
    CHECK(error(FrameDef{.name = "f", .open = "^A", .close = "^B", .body = "", .map = custom}) ==
          "f: empty body pattern");
    CHECK(error(FrameDef{.name = "f", .open = "(", .close = "^B", .map = custom})
              .starts_with("f: bad open regex: "));
    CHECK(error(FrameDef{.name = "f", .open = "^A", .close = ")", .map = custom})
              .starts_with("f: bad close regex: "));
    CHECK(error(FrameDef{.name = "f", .open = "^A", .close = "^B", .body = "[", .map = custom})
              .starts_with("f: bad body regex: "));
    CHECK(error(FrameDef{.name  = "f",
                         .open  = "^A",
                         .close = "^B",
                         .map   = EventMap{Target::Message, {}, {{"nope", "text"}}}}) ==
          "f: no field 'nope' to map");
    CHECK(checkFrameDef(FrameDef{.name = "f", .open = "^A", .close = "^B", .map = custom})
              .has_value());
}

TEST_CASE("ep07_frame compiled frames are shared by framers on two threads") {
    Profile profile;
    REQUIRE(loadInto(profile, "frame f open=^OPEN close=^CLOSE body=^\\d+$\n").errors.empty());
    auto kinds = userFrames(profile);
    REQUIRE(kinds.has_value());
    const auto run = [&kinds](int* closed) {
        parse::Framer framer;
        if (!framer.add((*kinds)[0])) return;
        for (int i = 0; i < 500; ++i) {
            (void)framer.feed("OPEN");
            (void)framer.feed("12");
            if (framer.feed("CLOSE").role == parse::FrameRole::Close) ++*closed;
        }
    };
    int         a = 0;
    int         b = 0;
    std::thread first(run, &a);
    std::thread second(run, &b);
    first.join();
    second.join();
    CHECK(a == 500);
    CHECK(b == 500);
}

TEST_CASE("ep07_map re-targets parse rules to info, message and the standard tags") {
    Profile    profile;
    LoadResult result =
        loadInto(profile, "parse depth regex=\"^DEPTH (\\d+) NODES (\\d+)$\" fields=d:int,n:int\n"
                          "parse say regex=\"^SAY (.*)$\" fields=t:string\n"
                          "parse cell regex=\"^CELL (\\S+) (\\S+)$\" fields=at:coord,what:string\n"
                          "parse status regex=\"^STAT (\\w+)=(\\d+)$\" fields=k:string,v:int\n"
                          "parse prog regex=\"^PROG (\\d+)/(\\d+)$\" fields=done:int,total:int\n"
                          "map depth info depth=d nodes=n\n"
                          "map say message text=t\n"
                          "map cell custom:gomo.cell coord=at label=what\n"
                          "map status custom:gomo.status key=k value=v\n"
                          "map prog custom:gomo.progress\n");
    CHECK(result.errors.empty());
    CHECK(profile.findShape("depth")->map ==
          EventMap{Target::Info, {}, {{"d", "depth"}, {"n", "nodes"}}});
    auto shapes = userShapes(profile);
    REQUIRE(shapes.has_value());
    grammar::ShapeSet set;
    for (auto& shape : *shapes) REQUIRE(set.add(grammar::Tier::User, std::move(shape)).has_value());
    CHECK(set.parse("DEPTH 9 NODES 1234") ==
          SearchEvent{InfoEvent{.depth = 9, .nodes = std::int64_t{1234}}});
    CHECK(set.parse("SAY hello there") == SearchEvent{MessageEvent{"hello there"}});
    CHECK(set.parse("CELL 3,4 vcf") ==
          SearchEvent{CustomEvent{
              "gomo.cell", {{"coord", Value{Coord{3, 4}}}, {"label", Value{std::string{"vcf"}}}}}});
    CHECK(set.parse("STAT hash=40") ==
          SearchEvent{CustomEvent{
              "gomo.status",
              {{"key", Value{std::string{"hash"}}}, {"value", Value{std::int64_t{40}}}}}});
    // No pairs: a custom map keeps every field under its own name.
    CHECK(set.parse("PROG 3/10") == SearchEvent{CustomEvent{"gomo.progress",
                                                            {{"done", Value{std::int64_t{3}}},
                                                             {"total", Value{std::int64_t{10}}}}}});
}

TEST_CASE("ep07_map re-targets a frame, also one loaded by an earlier call") {
    Profile profile;
    REQUIRE(load("a.ext", "frame board open=^BOARD close=^END$\n", profile).errors.empty());
    REQUIRE(load("b.ext", "map board message text=lines\n", profile).errors.empty());
    CHECK(frameEvents(profile, {"BOARD", "x . o", ". x .", "END"}) ==
          std::vector<SearchEvent>{MessageEvent{"x . o\n. x ."}});

    Profile renamed;
    REQUIRE(loadInto(renamed, "frame board open=^BOARD close=^END$\n"
                              "map board custom:gomo.status key=open value=lines\n")
                .errors.empty());
    CHECK(frameEvents(renamed, {"BOARD", "a", "END"}) ==
          std::vector<SearchEvent>{CustomEvent{
              "gomo.status",
              {{"key", Value{std::string{"BOARD"}}}, {"value", Value{std::string{"a"}}}}}});
}

TEST_CASE("ep07_map a bad map line is reported and leaves the rule as it was") {
    const std::string rule = "parse r regex=\"^R (\\S+) (\\d+)$\" fields=s:string,n:int\n";
    CHECK(failOn("", "map") == "u.ext:1: missing rule or frame name "
                               "(map <name> info|message|custom:<tag> [<to>=<from>...])");
    CHECK(failOn(rule, "map nope info") == "u.ext:1: no parse rule or frame 'nope' to map");
    CHECK(failOn(rule + "map r message text=s\n", "map r info") ==
          "u.ext:1: 'r' is already mapped");
    CHECK(failOn(rule, "map r") == "u.ext:1: missing target (info, message or custom:<tag>)");
    CHECK(failOn(rule, "map r board") ==
          "u.ext:1: bad target 'board' (info, message or custom:<tag>)");
    CHECK(failOn(rule, "map r custom:") ==
          "u.ext:1: bad target 'custom:' (info, message or custom:<tag>)");
    CHECK(failOn(rule, "map r custom:9x") ==
          "u.ext:1: bad tag '9x' (a letter, then letters, digits, - or _)");
    CHECK(failOn(rule, "map r custom:about", rejectAbout()) == "u.ext:1: 'about' is reserved");
    CHECK(failOn(rule, "map r info depth") == "u.ext:1: expected <to>=<from>, got 'depth'");
    CHECK(failOn(rule, "map r info depth=") == "u.ext:1: expected <to>=<from>, got 'depth='");
    CHECK(failOn(rule, "map r info depth=x") == "u.ext:1: r: no field 'x' to map");
    CHECK(failOn(rule, "map r info depth=s") ==
          "u.ext:1: r: string field 's' cannot fill info 'depth'");
    CHECK(failOn(rule, "map r message") == "u.ext:1: r: message maps exactly one field to 'text'");
    CHECK(failOn(rule, "map r custom:gomo.cell label=s") ==
          "u.ext:1: r: gomo.cell needs field 'coord'");
    CHECK(failOn(rule, "map r custom:gomo.other") ==
          "u.ext:1: r: tag 'gomo.other' is reserved (gomo.*)");
    CHECK(failOn(rule, "map r custom:gomo.progress done=s") ==
          "u.ext:1: r: gomo.progress field 'done' must be int");
    // An identity map would leave the rule looking unmapped, so a second map could follow.
    CHECK(failOn(rule, "map r custom:r") == "u.ext:1: map 'r' changes nothing");
    CHECK(failOn(rule + "map r custom:r s=s\n", "map r info") == "u.ext:1: 'r' is already mapped");
    CHECK(failOn(rule + "parse q regex=^Q\nframe f open=^A close=^B\n", "map r custom:q") ==
          "u.ext:1: tag 'q' is already a parse rule or frame name");
    CHECK(failOn(rule + "frame f open=^A close=^B\n", "map r custom:f") ==
          "u.ext:1: tag 'f' is already a parse rule or frame name");
    CHECK(failOn("frame f open=^A close=^B\n", "map f info depth=lines") ==
          "u.ext:1: f: string field 'lines' cannot fill info 'depth'");
    // A map before its rule names nothing yet.
    Profile    profile;
    LoadResult result = loadInto(profile, "map r info\n" + rule);
    REQUIRE(result.errors.size() == 1);
    CHECK(result.errors[0].message() == "t.ext:1: no parse rule or frame 'r' to map");
    CHECK(profile.findShape("r")->map == EventMap{Target::Custom, "r", {}});
}

TEST_CASE("ep07_doc a doc line sets an earlier command's doc") {
    Profile    profile;
    LoadResult result = loadInto(profile, "command vcn name=YXVCN args=int\n"
                                          "command hash name=YXHASHCLEAR\n"
                                          "doc vcn VCN search,   depth 2..4  # note\n"
                                          "doc hash \"clear  the table\"\n");
    CHECK(result.errors.empty());
    CHECK(result.unknown.empty());
    CHECK(profile.find("vcn")->doc == "VCN search, depth 2..4");
    CHECK(profile.find("hash")->doc == "clear  the table");
    Profile later;
    REQUIRE(load("a.ext", "command vcn name=YXVCN\n", later).errors.empty());
    REQUIRE(load("b.ext", "doc vcn later text\n", later).errors.empty());
    CHECK(later.find("vcn")->doc == "later text");
}

TEST_CASE("ep07_doc a bad doc line is reported with its line") {
    const std::string command = "command vcn name=YXVCN\n";
    CHECK(failOn(command, "doc") == "u.ext:1: missing command name (doc <command> <text>)");
    CHECK(failOn(command, "doc nope text") == "u.ext:1: no command 'nope' to document");
    CHECK(failOn(command + "doc vcn first\n", "doc vcn second") ==
          "u.ext:1: command 'vcn' already documented");
    CHECK(failOn(command, "doc vcn") == "u.ext:1: missing doc text");
    CHECK(failOn(command, "doc vcn \"\"") == "u.ext:1: missing doc text");
    CHECK(failOn(command, "doc vcn \"a\tb\"") == "u.ext:1: doc text holds a control character");
    CHECK(failOn(command, "doc vcn \"a\x7f\"") == "u.ext:1: doc text holds a control character");
}

TEST_CASE("ep07_doc checkCommandDef rejects a doc with a control character") {
    CommandDef def{.name = "vcn", .head = "YXVCN", .doc = "fine"};
    CHECK(checkCommandDef(def).has_value());
    def.doc = "bad\nline";
    CHECK(checkCommandDef(def).error() == "vcn: doc holds a control character");
}

TEST_CASE("ep07_frame frameEvent on an aborted frame gives an empty close") {
    const FrameDef def{
        .name = "f", .open = "^A", .close = "^B", .map = EventMap{Target::Custom, "f", {}}};
    const parse::Frame aborted{.kind = 0, .open = "A", .body = {"x", "y"}, .close = std::nullopt};
    CHECK(frameEvent(def, aborted) == SearchEvent{frameCustom("f", "A", "x\ny", "")});
}

TEST_CASE("ep07_map re-targets a parse rule loaded by an earlier call") {
    Profile profile;
    REQUIRE(
        load("a.ext", "parse say regex=\"^SAY (.*)$\" fields=t:string\n", profile).errors.empty());
    REQUIRE(load("b.ext", "map say message text=t\n", profile).errors.empty());
    CHECK(profile.findShape("say")->map == EventMap{Target::Message, {}, {{"t", "text"}}});
}

TEST_CASE("ep07_frame userFrames refuses a frame name used twice") {
    Profile profile;
    profile.frames.push_back(FrameDef{
        .name = "a", .open = "^A", .close = "^Z", .map = EventMap{Target::Custom, "a", {}}});
    profile.frames.push_back(profile.frames.back());
    auto kinds = userFrames(profile);
    REQUIRE_FALSE(kinds.has_value());
    CHECK(kinds.error() == "a: frame name used twice");
}
