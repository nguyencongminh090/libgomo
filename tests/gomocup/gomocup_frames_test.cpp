// EP-09: GomocupEngine assembles profile frames (GomocupFrames, gomocupProfileFrames).
#include <doctest.h>

#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../support/command_fakes.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/profile/loader.hpp"

using namespace gomo;
using namespace gomo::testing;

namespace {

// `board` (any body, mapped to a message) and `pv` (body lines start with `L `).
constexpr std::string_view kProfile = "frame board open=^BOARDTEXT close=^ENDTEXT$\n"
                                      "map board message text=lines\n"
                                      "frame pv open=^PV$ body=\"^L \" close=^PVEND$\n";

profile::Profile loaded(std::string_view text) {
    profile::Profile p;
    const auto       result = profile::load("t.ext", text, p);
    REQUIRE(result.errors.empty());
    return p;
}

// The ABOUT reply of an application, as gomo-cli parses it.
SearchEvent about(std::string_view line) {
    if (line.starts_with("name=")) return CustomEvent{"about", {}};
    return UnparsedEvent{std::string{line}};
}

GomocupFrames framesOf(std::string_view text, parse::LineParser protect = {}) {
    auto frames = gomocupProfileFrames(loaded(text), std::move(protect));
    REQUIRE(frames.has_value());
    return std::move(*frames);
}

struct Rig {
    Log           log;
    FakeTransport t{log};
    GomocupEngine e;
    explicit Rig(GomocupFrames frames, parse::LineParser parser = {})
        : e(t, std::move(parser), RequestEncoder{}, std::move(frames)) {
        REQUIRE(e.open());
    }
};

Position board() { return Position::create(15, 15).value(); }

SearchEvent single(std::string_view line) { return parse::parseGomocupLine(line); }

CustomEvent pvEvent(std::string lines) {
    return CustomEvent{"pv",
                       {{"open", Value{std::string{"PV"}}},
                        {"lines", Value{std::move(lines)}},
                        {"close", Value{std::string{"PVEND"}}}}};
}

void say(FakeTransport& t, std::initializer_list<std::string_view> lines) {
    for (std::string_view line : lines) t.say(line);
}

bool isPv(const SearchEvent& e) {
    const auto* custom = std::get_if<CustomEvent>(&e);
    return custom && custom->tag == "pv";
}

}  // namespace

TEST_CASE("ep09_frames a complete frame is one event, in line order with the lines around it") {
    Rig     r{framesOf(kProfile)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"MESSAGE a", "BOARDTEXT", "x o", ". x", "ENDTEXT", "MESSAGE b", "7,7"});
    CHECK(sink.get() == std::vector<SearchEvent>{single("MESSAGE a"), MessageEvent{"x o\n. x"},
                                                 single("MESSAGE b"), BestMoveEvent{{7, 7}}});
}

TEST_CASE("wkr07_rapfi complete V3 detail blocks become one InfoEvent each") {
    std::ifstream profileFile(GOMO_WKR07_PROFILE);
    REQUIRE(profileFile.is_open());
    const std::string text{std::istreambuf_iterator<char>{profileFile}, {}};
    const auto        profile = loaded(text);
    REQUIRE(profile.winrateScale == 1.0);
    REQUIRE(profile.frames.size() == 1);
    const std::pair<const char*, int> fixtures[] = {{"error-and-block.txt", 5},
                                                    {"mate-black-to-move.txt", 25},
                                                    {"wall-portal-style1.txt", 27},
                                                    {"white-to-move.txt", 22}};
    for (const auto& [name, expected] : fixtures) {
        CAPTURE(name);
        std::ifstream replay(std::string{GOMO_WKR07_FIXTURES} + '/' + name);
        REQUIRE(replay.is_open());
        auto frames = gomocupProfileFrames(profile);
        REQUIRE(frames.has_value());
        Rig     rig{std::move(*frames)};
        LogSink sink{rig.log, "search"};
        REQUIRE(rig.e.startSearch(board(), Limits{}, sink));
        std::string line;
        // The first line acknowledges START, before the search stream begins.
        REQUIRE(std::getline(replay, line));
        REQUIRE(line == "OK");

        std::vector<std::string> block;
        int                      count = 0;
        while (std::getline(replay, line)) {
            CAPTURE(line);
            // FakeTransport delivers to the sink on this thread.
            const auto before = sink.events.size();
            rig.t.say(line);
            if (line == "INFO PV DONE") {
                REQUIRE_FALSE(block.empty());
                REQUIRE(sink.events.size() == before + 1);
                const auto* info = std::get_if<InfoEvent>(&sink.events.back());
                REQUIRE(info);
                REQUIRE(info->candidates.size() == 1);
                const auto read = [&](std::string_view label) {
                    const std::string prefix = "INFO " + std::string(label) + ' ';
                    for (const std::string& entry : block) {
                        if (entry.starts_with(prefix)) return entry.substr(prefix.size());
                    }
                    FAIL("fixture block is missing " << label);
                    return std::string{};
                };
                const int          rank      = std::stoi(read("PV")) + 1;
                const auto         score     = lex::parseScore(read("EVAL"));
                const auto         pathText  = read("BESTLINE");
                const auto&        candidate = info->candidates.front();
                std::vector<Coord> path;
                for (const auto& cell : lex::splitLexemes(pathText)) {
                    path.push_back(lex::parseCoord(cell.text).value());
                }
                REQUIRE(score.has_value());
                REQUIRE_FALSE(path.empty());
                CHECK(info->depth == std::stoi(read("DEPTH")));
                CHECK(info->nodes == std::stoll(read("TOTALNODES")));
                CHECK(info->elapsed == std::chrono::milliseconds{std::stoll(read("TOTALTIME"))});
                CHECK(info->pvCount == std::stoi(read("NUMPV")));
                CHECK(info->sideToMove == Side::Black);
                CHECK(candidate.rank == rank);
                CHECK(candidate.score == score);
                CHECK(candidate.visits == std::stoll(read("NODES")));
                CHECK(candidate.winrate == std::stod(read("WINRATE")));
                CHECK(candidate.move == path.front());
                CHECK(candidate.principalVariation == path);
                CHECK(info->score == (rank == 1 ? score : std::nullopt));
                CHECK(info->principalVariation == (rank == 1 ? path : std::vector<Coord>{}));
                ++count;
                block.clear();
            } else if (line.starts_with("INFO ")) {
                if (block.empty()) REQUIRE(line.starts_with("INFO PV "));
                CHECK(sink.events.size() == before);
                block.push_back(line);
            } else {
                REQUIRE(block.empty());
                REQUIRE(sink.events.size() == before + 1);
                CHECK_FALSE(std::holds_alternative<UnparsedEvent>(sink.events.back()));
            }
        }
        CHECK(block.empty());
        CHECK(count == expected);
        REQUIRE_FALSE(sink.events.empty());
        CHECK(std::holds_alternative<BestMoveEvent>(sink.events.back()));
    }
}

TEST_CASE("ep09_frames a line failing the body test is parsed on its own, the frame stays open") {
    Rig     r{framesOf(kProfile)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"PV", "L 1", "MESSAGE hi", "L 2", "PVEND", "7,7"});
    CHECK(sink.get() == std::vector<SearchEvent>{single("MESSAGE hi"), pvEvent("L 1\nL 2"),
                                                 BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_frames an Until command waiting for custom:<frame> ends at the frame close") {
    Rig     r{framesOf(kProfile)};
    LogSink cmd{r.log, "cmd"};
    REQUIRE(r.e.execute(Command{.name = "YXPV", .completion = Command::Until{isPv}}, cmd));
    say(r.t, {"PV", "L 1"});
    LogSink other{r.log, "other"};
    CHECK(r.e.startSearch(board(), Limits{}, other).error() == EngineError::Busy);
    r.t.say("PVEND");
    CHECK(cmd.get() == std::vector<SearchEvent>{pvEvent("L 1")});
    CHECK(r.e.startSearch(board(), Limits{}, other).has_value());
}

TEST_CASE("ep09_frames lines outside a search or command reach no sink") {
    Rig r{framesOf(kProfile)};
    say(r.t, {"BOARDTEXT", "a", "ENDTEXT", "PV", "L 1", "7,7"});
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"MESSAGE x", "8,8"});
    CHECK(sink.get() == std::vector<SearchEvent>{single("MESSAGE x"), BestMoveEvent{{8, 8}}});
}

TEST_CASE("ep09_frames an engine without frames reads every line on its own") {
    Rig     r{GomocupFrames{}};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"BOARDTEXT", "x o", "ENDTEXT", "7,7"});
    CHECK(sink.get() == std::vector<SearchEvent>{single("BOARDTEXT"), single("x o"),
                                                 single("ENDTEXT"), BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_frames with frames but no toEvent a complete frame is read line by line") {
    GomocupFrames frames = framesOf(kProfile);
    frames.toEvent       = {};
    Rig     r{std::move(frames)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"PV", "L 1", "PVEND", "7,7"});
    CHECK(sink.get() == std::vector<SearchEvent>{single("PV"), single("L 1"), single("PVEND"),
                                                 BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_abort a move cuts a frame short: its lines first, then the move") {
    Rig     r{framesOf(kProfile)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"PV", "L 1", "7,7"});
    CHECK(sink.get() ==
          std::vector<SearchEvent>{single("PV"), single("L 1"), BestMoveEvent{{7, 7}}});
    // The frame is gone: its close is now a line of its own.
    LogSink next{r.log, "next"};
    REQUIRE(r.e.startSearch(board(), Limits{}, next));
    say(r.t, {"PVEND", "8,8"});
    CHECK(next.get() == std::vector<SearchEvent>{single("PVEND"), BestMoveEvent{{8, 8}}});
}

TEST_CASE("ep09_abort an ERROR line cuts a frame short and stays a message") {
    Rig     r{framesOf(kProfile)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"BOARDTEXT", "x o", "ERROR oops", "ENDTEXT", "7,7"});
    CHECK(sink.get() == std::vector<SearchEvent>{single("BOARDTEXT"), single("x o"),
                                                 MessageEvent{"ERROR oops"}, single("ENDTEXT"),
                                                 BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_abort SWAP cuts a frame short") {
    Rig     r{framesOf(kProfile)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"BOARDTEXT", "x", "SWAP"});
    CHECK(sink.get() == std::vector<SearchEvent>{single("BOARDTEXT"), single("x"), SwapEvent{}});
}

TEST_CASE("ep09_abort a protected line cuts a frame short and is never a frame line") {
    Rig     r{framesOf("frame any open=. close=^END$\n", about),
          parse::chainParsers(about, parse::parseGomocupLine)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"MESSAGE a", "name=\"Rapfi\"", "name=\"Rapfi\"", "END", "7,7"});
    // `MESSAGE a` opens a frame; the ABOUT reply cuts it short and never opens one itself.
    CHECK(sink.get() == std::vector<SearchEvent>{single("MESSAGE a"), CustomEvent{"about", {}},
                                                 CustomEvent{"about", {}}, single("END"),
                                                 BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_abort a frame whose open test matches a move never opens on it") {
    Rig     r{framesOf("frame mv open=\"^\\d+,\\d+$\" close=^END$\n")};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    r.t.say("7,7");
    CHECK(sink.get() == std::vector<SearchEvent>{BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_abort a forced command queued behind the search gets none of the frame's lines") {
    Rig     r{framesOf(kProfile)};
    LogSink search{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, search));
    LogSink cmd{r.log, "cmd"};
    REQUIRE(r.e.execute(Command{.name = "YXNBEST", .completion = Command::Search{}}, cmd,
                        {.force = true}));
    say(r.t, {"PV", "L 1", "9,9"});
    CHECK(search.get() ==
          std::vector<SearchEvent>{single("PV"), single("L 1"), BestMoveEvent{{9, 9}}});
    CHECK(cmd.get().empty());
    r.t.say("8,8");
    CHECK(cmd.get() == std::vector<SearchEvent>{BestMoveEvent{{8, 8}}});
}

TEST_CASE("ep09_abort a close cuts a frame short: its lines before the ErrorEvent") {
    Rig     r{framesOf(kProfile)};
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"PV", "L 1"});
    r.t.closeNow();
    CHECK(sink.get() == std::vector<SearchEvent>{single("PV"), single("L 1"),
                                                 ErrorEvent{"engine connection closed"}});
}

TEST_CASE("ep09_profile a profile with no frames gives no kinds") {
    auto frames = gomocupProfileFrames(loaded("parse r regex=^R\n"));
    REQUIRE(frames.has_value());
    CHECK(frames->framer.kindCount() == 0);
}

TEST_CASE("ep09_profile a bad hand-built frame is an error naming it") {
    profile::Profile p;
    p.frames.push_back(profile::FrameDef{
        .name = "f", .open = "", .close = "^B", .map = {profile::Target::Custom, "f", {}}});
    auto frames = gomocupProfileFrames(p);
    REQUIRE_FALSE(frames.has_value());
    CHECK(frames.error() == "f: frame has no open pattern");
}

TEST_CASE("ep09_profile kinds in profile order, each frame through its own map, guarded") {
    GomocupFrames frames = framesOf(kProfile, about);
    REQUIRE(frames.framer.kindCount() == 2);
    CHECK(frames.framer.kind(0)->name == "board");
    CHECK(frames.framer.kind(1)->name == "pv");
    REQUIRE(frames.toEvent);
    const parse::Frame boardFrame{
        .kind = 0, .open = "BOARDTEXT", .body = {"a", "b"}, .close = "ENDTEXT"};
    CHECK(frames.toEvent(boardFrame) == SearchEvent{MessageEvent{"a\nb"}});
    const parse::Frame pvFrame{.kind = 1, .open = "PV", .body = {"L 1"}, .close = "PVEND"};
    CHECK(frames.toEvent(pvFrame) == SearchEvent{pvEvent("L 1")});
    // The protect test is a terminal: it aborts an open frame.
    CHECK(frames.framer.feed("PV").role == parse::FrameRole::Open);
    const parse::FrameStep step = frames.framer.feed("name=\"x\"");
    CHECK(step.role == parse::FrameRole::Outside);
    REQUIRE(step.ended.has_value());
    CHECK_FALSE(step.ended->complete());
}

TEST_CASE("ep09_frames a frame opened before the search and closed during it reaches the search") {
    Rig r{framesOf(kProfile)};
    say(r.t, {"PV", "L 1"});  // no sink yet: still fed, so the frame is open
    LogSink sink{r.log, "search"};
    REQUIRE(r.e.startSearch(board(), Limits{}, sink));
    say(r.t, {"L 2", "PVEND", "7,7"});
    CHECK(sink.get() == std::vector<SearchEvent>{pvEvent("L 1\nL 2"), BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_abort a move cuts a frame short under a running Until command") {
    Rig     r{framesOf(kProfile)};
    LogSink cmd{r.log, "cmd"};
    REQUIRE(r.e.execute(Command{.name = "YXPV", .completion = Command::Until{isPv}}, cmd));
    say(r.t, {"PV", "L 1", "7,7"});
    CHECK(cmd.get() ==
          std::vector<SearchEvent>{single("PV"), single("L 1"), BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_abort a frame open when an Until command ends outside it goes to the next sink") {
    // The documented rule (GomocupEngine constructor): only a terminal line or a close cuts a
    // frame short; an Until ended by another line leaves it assembling.
    const auto isDone = [](const SearchEvent& e) {
        const auto* m = std::get_if<MessageEvent>(&e);
        return m && m->text == "done";
    };
    Rig     r{framesOf(kProfile)};
    LogSink first{r.log, "first"};
    REQUIRE(r.e.execute(Command{.name = "YXA", .completion = Command::Until{isDone}}, first));
    say(r.t, {"PV", "L 1", "MESSAGE done"});
    CHECK(first.get() == std::vector<SearchEvent>{single("MESSAGE done")});
    LogSink next{r.log, "next"};
    REQUIRE(r.e.startSearch(board(), Limits{}, next));
    say(r.t, {"PVEND", "7,7"});
    CHECK(next.get() == std::vector<SearchEvent>{pvEvent("L 1"), BestMoveEvent{{7, 7}}});
}

TEST_CASE("ep09_profile the frames hold the Gomocup terminals on their own") {
    GomocupFrames frames = framesOf(kProfile);
    CHECK(frames.framer.feed("BOARDTEXT").role == parse::FrameRole::Open);
    const parse::FrameStep step = frames.framer.feed("7,7");
    CHECK(step.role == parse::FrameRole::Outside);
    REQUIRE(step.ended.has_value());
    CHECK_FALSE(step.ended->complete());
    CHECK(frames.framer.feed("SWAP").role == parse::FrameRole::Outside);
}

TEST_CASE("ep09_profile a frame name used twice is an error, not a shifted map") {
    profile::Profile        p;
    const profile::EventMap map{profile::Target::Custom, "a", {}};
    p.frames.push_back(profile::FrameDef{.name = "a", .open = "^A", .close = "^Z", .map = map});
    p.frames.push_back(profile::FrameDef{.name = "a", .open = "^B", .close = "^Z", .map = map});
    auto frames = gomocupProfileFrames(p);
    REQUIRE_FALSE(frames.has_value());
    CHECK(frames.error() == "a: frame name used twice");
}
