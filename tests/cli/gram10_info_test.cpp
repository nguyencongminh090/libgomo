// GRAM-10: gomo-cli INFO lines built with Setter / formatSetter. The expected lines were frozen
// from the pre-GRAM-10 code (hand-built with std::to_string), so any byte change fails here.
#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "../support/search_requests.hpp"
#include "gomo/core/command_port.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "wiring/gomocup_protocol.hpp"

using gomo::BoardLayout;
using gomo::Coord;
using gomo::Limits;
using gomo::Position;
using gomo::Rules;
using gomo::SearchRequest;
using gomo::Value;
using namespace std::chrono_literals;

namespace {

using Lines = std::vector<std::string>;

// Every setting and layout key the setup lines know, on a rectangular board.
SearchRequest fullRequest() {
    BoardLayout layout{.torus   = true,
                       .blocked = {Coord{0, 0}, Coord{3, 4}},
                       .portals = {{{1, 1}, {2, 2}}, {{5, 6}, {7, 8}}}};
    layout.extensions["cross_portal"] = std::int64_t{1};
    layout.extensions["flag"]         = true;
    auto position                     = Position::create(20, 15, layout);
    REQUIRE(position);
    REQUIRE(position->play(Coord{9, 9}));
    Rules rules;
    rules.maxMoves              = 225;
    rules.extensions["caro"]    = std::int64_t{8};
    rules.extensions["komi"]    = 0.5;
    rules.extensions["name"]    = std::string{"a b"};
    rules.extensions["neg"]     = std::int64_t{-3};
    rules.extensions["targets"] = std::vector<Coord>{{1, 2}, {3, 4}};
    const Limits limits{.turnTime  = 1500ms,
                        .matchTime = 3'000'000'000ms,
                        .maxDepth  = 12,
                        .maxNodes  = 9'000'000'000};
    return SearchRequest{rules, *position, limits};
}

const Lines kFullSetup{"RECTSTART 20,15",
                       "INFO rule 0",
                       "INFO max_moves 225",
                       "INFO timeout_turn 1500",
                       "INFO timeout_match 3000000000",
                       "INFO max_depth 12",
                       "INFO max_node 9000000000",
                       "INFO caro 8",
                       "INFO komi 0.5",
                       "INFO name a b",
                       "INFO neg -3",
                       "INFO targets 1,2 3,4",
                       "INFO cross_portal 1",
                       "INFO flag 1",
                       "INFO WALL 0,0",
                       "INFO WALL 3,4",
                       "INFO TORUS 1",
                       "INFO YXPORTAL 1,1 2,2",
                       "INFO YXPORTAL 5,6 7,8"};

Lines concat(Lines head, const Lines& tail) {
    head.insert(head.end(), tail.begin(), tail.end());
    return head;
}

}  // namespace

TEST_CASE("gram10_setup: every setting, extension and layout line is byte-identical") {
    const auto lines = gomo::encode::gomocupSetupLines(fullRequest());
    REQUIRE(lines);
    CHECK(*lines == kFullSetup);
}

TEST_CASE("gram10_setup: a square board with no limits sends START and the rule only") {
    auto position = Position::create(15, 15);
    REQUIRE(position);
    const auto lines = gomo::encode::gomocupSetupLines(gomo::test::makeRequest({}, *position));
    REQUIRE(lines);
    CHECK(*lines == Lines{"START 15", "INFO rule 0"});
}

TEST_CASE("gram10_request: the encoded request keeps the setup lines and the BOARD block") {
    const auto lines = gomo::cli::encodeGomocupRequest(fullRequest());
    REQUIRE(lines);
    CHECK(*lines == concat(kFullSetup, {"BOARD", "9,9,2", "0,0,3", "3,4,3", "DONE"}));
}

TEST_CASE("gram10_analyze: YXANALZ follows the same setup lines") {
    const gomo::cli::GomocupProtocol protocol;
    const std::vector<Coord>         candidates{{6, 6}};
    const auto                       command = protocol.analyze(fullRequest(), candidates);
    REQUIRE(command);
    CHECK(gomo::commandLines(*command) == concat(kFullSetup, {"YXBOARD", "9,9,2", "0,0,3", "3,4,3",
                                                              "DONE", "YXANALZ", "6,6", "DONE"}));
}

TEST_CASE("gram10_extension: a setup=position command sends the same setup lines") {
    // EP-06: the def declares no args but gets one; encode::profileCommand refuses that, so this
    // row runs on the frozen pre-EP-06 builder (ep06_wiring covers gomo-cli's own).
    gomo::cli::legacy_ext::ExtCommandDef def{.name = "vct", .head = "INFO VCTHREAD"};
    def.setupPosition = true;
    const std::vector<Value> args{std::int64_t{4}};
    const auto command = gomo::cli::legacy_ext::gomocupExtension(def, args, fullRequest());
    REQUIRE(command);
    CHECK(gomo::commandLines(*command) ==
          concat(kFullSetup, {"YXBOARD", "9,9,2", "0,0,3", "3,4,3", "DONE", "INFO VCTHREAD 4"}));
}
