#include <doctest.h>

#include <chrono>
#include <string>

#include "gomo/parse/gomocup_parser.hpp"

using namespace gomo;
using namespace std::chrono_literals;
using gomo::parse::parseGomocupLine;

namespace {
// Line shapes follow Rapfi command/gomocup.cpp, search/searchoutput.cpp, core/iohelper.cpp.
template <class T> const T* as(const SearchEvent& e) { return std::get_if<T>(&e); }
}  // namespace

TEST_CASE("parse_messages: ERROR becomes ErrorEvent, MESSAGE text MessageEvent, rest Unparsed") {
    auto err = parseGomocupLine("ERROR Unsupported board size!");
    REQUIRE(as<ErrorEvent>(err));
    CHECK(as<ErrorEvent>(err)->message == "Unsupported board size!");
    CHECK(*as<ErrorEvent>(parseGomocupLine("ERROR")) == ErrorEvent{""});

    auto msg = parseGomocupLine("MESSAGE Transposition table cleared.");
    REQUIRE(as<MessageEvent>(msg));
    CHECK(as<MessageEvent>(msg)->text == "Transposition table cleared.");

    for (const char* l : {"DEBUG x", "ERRORS", "UNKNOWN cmd", ""}) {
        auto e = parseGomocupLine(l);
        REQUIRE(as<UnparsedEvent>(e));
        CHECK(as<UnparsedEvent>(e)->line == l);
    }
}

TEST_CASE("parse_move: x,y and SWAP; malformed coordinates are Unparsed") {
    CHECK(*as<BestMoveEvent>(parseGomocupLine("7,7")) == BestMoveEvent{{7, 7}});
    CHECK(*as<BestMoveEvent>(parseGomocupLine("0,14\r")) == BestMoveEvent{{0, 14}});
    CHECK(as<SwapEvent>(parseGomocupLine("SWAP")));
    for (const char* l :
         {"-1,3", "3,-1", "a,b", "3,", ",3", "3,4,5", "+3,4", "99999999999,1", "7,7 8,8", "3, 4"}) {
        INFO(l);
        CHECK(as<UnparsedEvent>(parseGomocupLine(l)));
    }
}

TEST_CASE("parse_info: UCI-like MESSAGE gives depth, eval, nodes, time and pv") {
    auto e = parseGomocupLine("MESSAGE depth 10-14 ev -34 n 1.25M n/ms 800 tm 900 pv 7,7 8,8 H9");
    REQUIRE(as<InfoEvent>(e));
    const auto& i = *as<InfoEvent>(e);
    CHECK(i.depth == 10);
    CHECK(i.score == Score{Score::Kind::Eval, -34});
    CHECK(i.nodes == 1'250'000);
    CHECK(i.elapsed == 900ms);
    CHECK(i.principalVariation == std::vector<Coord>{{7, 7}, {8, 8}, {7, 8}});
}

TEST_CASE("parse_info: partial lines fill only what is present") {
    auto e = parseGomocupLine("MESSAGE depth 5 ev 12");
    REQUIRE(as<InfoEvent>(e));
    const auto& i = *as<InfoEvent>(e);
    CHECK(i.depth == 5);
    CHECK(i.score == Score{Score::Kind::Eval, 12});
    CHECK_FALSE(i.nodes);
    CHECK_FALSE(i.elapsed);
    CHECK(i.principalVariation.empty());

    auto m = parseGomocupLine("MESSAGE multipv 2 ev 7 pv 1,1");
    REQUIRE(as<InfoEvent>(m));
    CHECK_FALSE(as<InfoEvent>(m)->score);
    CHECK(as<InfoEvent>(m)->principalVariation.empty());
    REQUIRE(as<InfoEvent>(m)->candidates.size() == 1);
    CHECK(as<InfoEvent>(m)->candidates[0].rank == 2);
    CHECK(as<InfoEvent>(m)->candidates[0].move == Coord{1, 1});
    CHECK(as<InfoEvent>(m)->candidates[0].score == Score{Score::Kind::Eval, 7});
    CHECK(as<InfoEvent>(m)->candidates[0].principalVariation == std::vector<Coord>{{1, 1}});

    // Truncated or garbled tails never throw and never lose the line.
    for (const char* l : {"MESSAGE depth", "MESSAGE depth x ev y", "MESSAGE depth 5 ev"}) {
        INFO(l);
        CHECK_NOTHROW((void)parseGomocupLine(l));
    }
    CHECK(as<MessageEvent>(parseGomocupLine("MESSAGE depth x ev y")));
}

TEST_CASE("parse_unknown: any line is total and keeps its text") {
    for (const char* l :
         {"OK", "FORBID 0102.", "MESSAGE depth", "\t", "(1) 34 | V 1.2K | SD 12 | H8"}) {
        auto e = parseGomocupLine(l);
        if (auto* u = as<UnparsedEvent>(e)) CHECK(u->line == l);
    }
    CHECK(as<UnparsedEvent>(parseGomocupLine("OK")));
    CHECK(as<MessageEvent>(parseGomocupLine("MESSAGE Depth five | Eval x | Time soon")));
}

TEST_CASE("wkr05_parse: Gomocup parser maps ev +M* and -M* and keeps existing score forms") {
    const auto win = parseGomocupLine("MESSAGE depth 2-2 ev +M* n 120 tm 10 pv G8");
    REQUIRE(as<InfoEvent>(win));
    CHECK(as<InfoEvent>(win)->score == Score{Score::Kind::MateUnknown, 0});

    const auto loss = parseGomocupLine("MESSAGE depth 2-2 ev -M* n 120 tm 10 pv G8");
    REQUIRE(as<InfoEvent>(loss));
    CHECK(as<InfoEvent>(loss)->score == Score{Score::Kind::MatedUnknown, 0});

    const auto ranked = parseGomocupLine("MESSAGE multipv 2 depth 4 ev +M* pv H8");
    REQUIRE(as<InfoEvent>(ranked));
    REQUIRE(as<InfoEvent>(ranked)->candidates.size() == 1);
    CHECK(as<InfoEvent>(ranked)->candidates[0].score == Score{Score::Kind::MateUnknown, 0});

    const auto normal = parseGomocupLine("MESSAGE Depth 5 | Eval -M* | Node 10");
    REQUIRE(as<InfoEvent>(normal));
    CHECK(as<InfoEvent>(normal)->score == Score{Score::Kind::MatedUnknown, 0});

    const auto mate3 = parseGomocupLine("MESSAGE depth 2-2 ev +M3 n 50 tm 5 pv G8");
    REQUIRE(as<InfoEvent>(mate3));
    CHECK(as<InfoEvent>(mate3)->score == Score{Score::Kind::MateIn, 3});

    const auto mated2 = parseGomocupLine("MESSAGE depth 2-2 ev -M2 n 50 tm 5 pv G8");
    REQUIRE(as<InfoEvent>(mated2));
    CHECK(as<InfoEvent>(mated2)->score == Score{Score::Kind::MatedIn, 2});

    const auto eval = parseGomocupLine("MESSAGE depth 2-2 ev -61 n 50 tm 5 pv G8");
    REQUIRE(as<InfoEvent>(eval));
    CHECK(as<InfoEvent>(eval)->score == Score{Score::Kind::Eval, -61});
}
