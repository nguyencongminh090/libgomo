// EP-05: Gomocup commands built from a profile command (encode::profileCommand) and the
// layout-aware setup lines (encode::gomocupSetupLines), alone and through GomocupEngine::execute.
#include <doctest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "../support/command_fakes.hpp"
#include "../support/search_requests.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/profile/completion.hpp"

using namespace gomo;
using gomo::testing::FakeTransport;
using gomo::testing::Lines;
using gomo::testing::Log;
using profile::ArgType;
using profile::CommandDef;

namespace {

Position played(BoardLayout layout = {}, int width = 15, int height = 15) {
    auto p = Position::create(width, height, std::move(layout));
    REQUIRE(p);
    REQUIRE(p->play({7, 7}));
    REQUIRE(p->play({8, 7}));
    return *p;
}

BoardLayout fullLayout() {
    BoardLayout layout;
    layout.blocked = {Coord{0, 0}, Coord{14, 1}};
    layout.torus   = true;
    layout.portals = {{Coord{1, 1}, Coord{13, 13}}};
    layout.extensions.emplace("caro_gap", std::int64_t{2});
    return layout;
}

SearchRequest request(Position position, Rules rules = {}) {
    Limits limits;
    limits.turnTime = std::chrono::milliseconds{1000};
    return test::makeRequest(std::move(rules), std::move(position), limits);
}

CommandDef def(std::string head) { return CommandDef{.name = "x", .head = std::move(head)}; }

Lines lines(const std::expected<Command, EngineError>& built) {
    REQUIRE(built.has_value());
    return commandLines(*built);
}

struct Collect final : EventSink {
    void                     onEvent(const SearchEvent& e) override { events.push_back(e); }
    std::vector<SearchEvent> events;
};

bool isErrorReply(const SearchEvent& e) {
    const auto* m = std::get_if<MessageEvent>(&e);
    return m && m->text.starts_with("ERROR");
}

}  // namespace

TEST_CASE("ep05_gomocup setup lines carry limits, extension keys, walls, torus and portals") {
    Rules rules;
    rules.extensions.emplace("caro", true);
    rules.maxMoves = 200;
    const auto built =
        encode::gomocupSetupLines(request(*Position::create(15, 15, fullLayout()), rules));
    REQUIRE(built.has_value());
    CHECK(*built == Lines{"START 15", "INFO rule 0", "INFO max_moves 200", "INFO timeout_turn 1000",
                          "INFO caro 1", "INFO caro_gap 2", "INFO WALL 0,0", "INFO WALL 14,1",
                          "INFO TORUS 1", "INFO YXPORTAL 1,1 13,13"});

    const auto rect = encode::gomocupSetupLines(request(*Position::create(15, 10)));
    REQUIRE(rect.has_value());
    CHECK(rect->front() == "RECTSTART 15,10");

    Rules noId;
    noId.board   = BoardRule::Renju;
    noId.opening = OpeningRule::Swap2;
    CHECK(encode::gomocupSetupLines(request(played(), noId)).error() == EngineError::Unsupported);
    CHECK(encode::gomocupWallLines(fullLayout()) == Lines{"0,0,3", "14,1,3"});
}

TEST_CASE("ep05_gomocup a plain command is its head and arguments, completion None") {
    CommandDef d = def("INFO VCTHREAD");
    d.args       = {ArgType::Int};
    const std::vector<Value> args{std::int64_t{2}};
    const auto               built = encode::profileCommand(d, args, request(played()));
    REQUIRE(built.has_value());
    CHECK(commandLines(*built) == Lines{"INFO VCTHREAD 2"});
    CHECK(std::holds_alternative<Command::None>(built->completion));

    // `until` does not change what is built: the caller sets the completion.
    d.until = profile::Until{.error = true};
    CHECK(lines(encode::profileCommand(d, args, request(played()))) == Lines{"INFO VCTHREAD 2"});
}

TEST_CASE("ep05_gomocup every argument type is formatted in order") {
    CommandDef d = def("T");
    d.args       = {ArgType::Int,    ArgType::Double, ArgType::Bool,
                    ArgType::String, ArgType::Coord,  ArgType::Coords};
    const std::vector<Value> args{
        std::int64_t{-3},         1.5,         false,
        std::string{"two words"}, Coord{3, 4}, std::vector<Coord>{{1, 2}, {5, 6}}};
    CHECK(lines(encode::profileCommand(d, args, request(played()))) ==
          Lines{"T -3 1.5 0 two words 3,4 1,2 5,6"});
}

TEST_CASE("ep05_gomocup setup=position sends the setup and a YXBOARD block before the head") {
    CommandDef d    = def("YXVCN");
    d.args          = {ArgType::Int};
    d.setupPosition = true;
    const std::vector<Value> args{std::int64_t{1}};
    CHECK(lines(encode::profileCommand(d, args, request(played(fullLayout())))) ==
          Lines{"START 15", "INFO rule 0", "INFO timeout_turn 1000", "INFO caro_gap 2",
                "INFO WALL 0,0", "INFO WALL 14,1", "INFO TORUS 1", "INFO YXPORTAL 1,1 13,13",
                "YXBOARD", "7,7,1", "8,7,2", "0,0,3", "14,1,3", "DONE", "YXVCN 1"});
}

TEST_CASE("ep05_gomocup block=position puts the moves and walls after the head, then the end") {
    CommandDef d    = def("YXHEAD");
    d.blockPosition = true;
    d.terminator    = "END";
    CHECK(lines(encode::profileCommand(d, {}, request(played(fullLayout())))) ==
          Lines{"YXHEAD", "7,7,1", "8,7,2", "0,0,3", "14,1,3", "END"});

    d.blockPosition = false;
    CHECK(lines(encode::profileCommand(d, {}, request(played()))) == Lines{"YXHEAD", "END"});
}

TEST_CASE("ep05_gomocup a bad definition or bad arguments are Unsupported") {
    const auto req     = request(played());
    const auto refused = [&](const CommandDef& d, const std::vector<Value>& args) {
        return encode::profileCommand(d, args, req).error() == EngineError::Unsupported;
    };
    CHECK(refused(def(""), {}));
    CHECK(refused(def("A\nB"), {}));
    CommandDef term = def("A");
    term.terminator = "DO\nNE";
    CHECK(refused(term, {}));

    CommandDef one = def("A");
    one.args       = {ArgType::Int};
    CHECK(refused(one, {}));
    CHECK(refused(one, {std::int64_t{1}, std::int64_t{2}}));
    CHECK(refused(one, {1.0}));

    CommandDef dbl = def("A");
    dbl.args       = {ArgType::Double};
    CHECK(refused(dbl, {std::numeric_limits<double>::quiet_NaN()}));
    CHECK(refused(dbl, {std::numeric_limits<double>::infinity()}));
    CHECK(refused(dbl, {std::int64_t{1}}));
    CHECK(refused(one, {std::string{"1"}}));

    CommandDef str = def("A");
    str.args       = {ArgType::String};
    CHECK(refused(str, {std::string{"a\nSTART 15"}}));
    CHECK(refused(str, {std::string{"a\r"}}));

    CommandDef cell = def("A");
    cell.args       = {ArgType::Coord};
    CHECK(refused(cell, {Coord{15, 0}}));
    CHECK(refused(cell, {Coord{-1, 3}}));
    CHECK(refused(cell, {std::vector<Coord>{{1, 1}}}));

    CommandDef cells = def("A");
    cells.args       = {ArgType::Coords};
    CHECK(refused(cells, {std::vector<Coord>{}}));
    CHECK(refused(cells, {std::vector<Coord>{{1, 1}, {0, 15}}}));
    CHECK(refused(cells, {Coord{1, 1}}));

    CommandDef setup    = def("A");
    setup.setupPosition = true;
    Rules noId;
    noId.board   = BoardRule::Renju;
    noId.opening = OpeningRule::Swap2;
    CHECK(encode::profileCommand(setup, {}, request(played(), noId)).error() ==
          EngineError::Unsupported);
}

TEST_CASE("ep05_gomocup through GomocupEngine::execute the command ends on its token reply") {
    Log           log;
    FakeTransport t{log};
    GomocupEngine e{t};
    REQUIRE(e.open());
    CommandDef d = def("YXHASHCLEAR");
    d.until      = profile::Until{.error = true, .tokens = {"Transposition table cleared"}};
    auto built   = encode::profileCommand(d, {}, request(played()));
    REQUIRE(built.has_value());
    built->completion = profile::completion(*d.until, isErrorReply);

    Collect sink;
    REQUIRE(e.execute(*built, sink));
    CHECK(t.lines() == Lines{"YXHASHCLEAR"});
    CHECK(e.execute(*built, sink).error() == EngineError::Busy);
    t.say("MESSAGE working");
    CHECK(e.execute(*built, sink).error() == EngineError::Busy);
    t.say("Transposition table cleared");
    REQUIRE_FALSE(sink.events.empty());
    // Finished: the next command is accepted.
    CHECK(e.execute(*built, sink).has_value());
}

TEST_CASE("ep05_gomocup through GomocupEngine::execute a move or an ERROR reply ends it too") {
    for (const char* reply : {"7,8", "ERROR Unknown command: YXVCN"}) {
        CAPTURE(reply);
        Log           log;
        FakeTransport t{log};
        GomocupEngine e{t};
        REQUIRE(e.open());
        CommandDef d    = def("YXVCN");
        d.args          = {ArgType::Int};
        d.setupPosition = true;
        d.until         = profile::Until{.error = true, .customTags = {"never"}};
        const std::vector<Value> args{std::int64_t{1}};
        auto                     built = encode::profileCommand(d, args, request(played()));
        REQUIRE(built.has_value());
        built->completion = profile::completion(*d.until, isErrorReply);

        Collect sink;
        REQUIRE(e.execute(*built, sink));
        CHECK(t.lines().back() == "YXVCN 1");
        t.say("MESSAGE thinking");
        CHECK(e.execute(*built, sink).error() == EngineError::Busy);
        t.say(reply);
        CHECK(e.execute(*built, sink).has_value());
    }
}

TEST_CASE("ep05_gomocup without the error callback an ERROR reply does not end it") {
    Log           log;
    FakeTransport t{log};
    GomocupEngine e{t};
    REQUIRE(e.open());
    CommandDef d = def("YXVCN");
    d.until      = profile::Until{.error = true};
    auto built   = encode::profileCommand(d, {}, request(played()));
    REQUIRE(built.has_value());
    built->completion = profile::completion(*d.until, {});

    Collect sink;
    REQUIRE(e.execute(*built, sink));
    t.say("ERROR Unknown command: YXVCN");
    CHECK(e.execute(*built, sink).error() == EngineError::Busy);
    t.say("7,8");
    CHECK(e.execute(*built, sink).has_value());
}
