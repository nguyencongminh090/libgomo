#include <doctest.h>

#include <chrono>
#include <cstddef>
#include <fstream>
#include <string>
#include <variant>
#include <vector>

#include "gomo/core/token.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "legacy_gomocup_parser.hpp"

using namespace gomo;

namespace {

std::vector<std::string> fixtureLines() {
    std::vector<std::string> lines;
    for (const char* name : {"rapfi-brief-default.txt", "rapfi-nbest-normal.txt",
                             "rapfi-normal-partial.txt", "rapfi-ucilike-partial.txt"}) {
        const auto    path = std::string{GOMO_FIXTURE_DIR} + "/" + name;
        std::ifstream in(path);
        REQUIRE_MESSAGE(in.is_open(), path);
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
    }
    return lines;
}

}  // namespace

TEST_CASE("gram06_fixtures: every recorded Rapfi line gives the old parser's event") {
    const auto lines = fixtureLines();
    REQUIRE(lines.size() >= 100);
    for (const auto& line : lines) {
        const auto event = parse::parseGomocupLine(line);
        CHECK_MESSAGE(event == legacy06::parseGomocupLine(line), line);
        if (const auto* message = std::get_if<MessageEvent>(&event)) {
            CHECK_MESSAGE("MESSAGE " + message->text == line, line);
        }
    }
}

TEST_CASE("gram06_same: the edge corpus gives the old parser's event") {
    const std::vector<std::string> corpus{
        "7,7",
        "0,14\r",
        " 7,7",
        "-1,3",
        "3,-1",
        "a,b",
        "3,",
        ",3",
        "3,4,5",
        "+3,4",
        "99999999999,1",
        "7,7 8,8",
        "3, 4",
        "H8",
        "SWAP",
        "SWAP\t",
        "SWAP x",
        "ERROR Unsupported board size!",
        "ERROR",
        "ERROR\t",
        "ERROR \t",
        "ERROR ",
        "ERROR  x",
        "ERROR \tfoo",
        "ERRORS",
        "ERROR\tfoo",
        "MESSAGE",
        "MESSAGE ",
        "MESSAGE\tx",
        "OK",
        "FORBID 0102.",
        "",
        "\t",
        "MESSAGE  x",
        "MESSAGE depth 10-14 ev -34 n 1.25M n/ms 800 tm 900 pv 7,7 8,8 H9",
        "MESSAGE depth 5-x ev 3",
        "MESSAGE depth 5- ev 3",
        "MESSAGE depth 5 depth x",
        "MESSAGE depth",
        "MESSAGE depth x ev y",
        "MESSAGE ev 3 depth 5",
        "MESSAGE multipv 0 ev 7 pv 1,1",
        "MESSAGE multipv x ev 7 pv 1,1",
        "MESSAGE multipv x multipv 1 ev 7",
        "MESSAGE multipv 1 unknown foo",
        "MESSAGE multipv 2 ev 7 pv 1,1",
        "MESSAGE depth 5 ev",
        "MESSAGE Speed 333K | Depth 5-6 | Eval -170 | Node 373 | Time 1ms",
        "MESSAGE [Pondering] Depth 7-9 | Eval -M3 | Time 2h | H8",
        "MESSAGE Bestline H7 J9 I9 I10",
        "MESSAGE Bestline",
        "MESSAGE Bestline x",
        "MESSAGE  Bestline H8",
        "MESSAGE (2) 34 | 5-6 | E5 B2",
        "MESSAGE (1) 34 (W 50.00, D 10.00, S 0.10) | V 1K | SD 12 | E5 B2",
        "MESSAGE (1) 34 | | 5-6 | E5",
        "MESSAGE Depth 5 extra | Eval 34 more",
        "MESSAGE | Depth 5",
        "MESSAGE (0) 34 | 5-6 | E5",
        "MESSAGE (x) 34 | 5-6",
        "MESSAGE (1)34 | 5-6",
        "MESSAGE ( 1) 34 | 5-6",
        "MESSAGE OptiTime 873ms | MaxTime 970ms",
        "MESSAGE Depth | | ",
        "MESSAGE Speed fast | Depth x",
        "MESSAGE Visits 100 Winrate 50%",
        "MESSAGE [Pondering] depth 5",
        "MESSAGE [Pondering] [Pondering] Depth 5",
        "MESSAGE  [Pondering] Depth 5",
        "MESSAGE Speed 12K | Visit 100 | Time 3ms",
        "MESSAGE Speed 1K | V 10",
        "MESSAGE Transposition table cleared.",
        "DEBUG x",
        "UNKNOWN cmd",
        "MESSAGE depth 5 ev 12",
        "(1) 34 | V 1.2K | SD 12 | H8",
        "MESSAGE Depth five | Eval x | Time soon",
        "MESSAGE Speed 2M | Depth 20-31 | Eval +M5 | Node 12M | Time 3min",
        "MESSAGE Depth 4-5 | Eval 0 | Time 12s | E5 B2 A1 B1",
        "MESSAGE (1) 34 (W 50.00, D 10.00, S 0.10) | V 1K | SD 12 | E5",
        "MESSAGE depth 2-3 ev 0 n 73 n/ms 73 tm 1 pv E5 B2",
        "MESSAGE Load config from x",
        "MESSAGE multipv 1 ev 7 pv 1,1",
        "MESSAGE (2) -12 (W 45.25, D 5.50, S 0.20) | V 2.5M | SD 8 | H8",
        "MESSAGE depth 10-14 multipv 1 ev -34 n 1.25M n/ms 800 tm 900 pv 7,7 8,8",
        "MESSAGE depth 10-14 multipv 2 ev 12 n 1.25M n/ms 800 tm 900 pv E5 B2",
        "MESSAGE multipv 1 ev 42 w 61.25 d 12.50 stdev 0.15 v 1.5K seldepth 14 "
        "n 2.4M tm 500 prior 0.30 pv H8 G8",
        "MESSAGE multipv 2 ev -10 w 40.00 d 20.00 stdev 0.20 v 500 seldepth 10 "
        "n 2.4M prior 0.10 pv 1,1 2,2",
        "MESSAGE multipv 1 ev 0 w 105.00 d -1.00 pv H8",
        "MESSAGE (1) 0 (W 120.00, D -2.00, S 0.10) | V 10 | SD 5 | H8",
        "MESSAGE Bestline H7 J9",
        "MESSAGE Speed 333K | Depth 5-6 | Eval -67 | Node 373 | Time 1ms",
        "MESSAGE Depth 4-5 | Eval 0 | Time 1ms | E5 B2",
        "MESSAGE (x) 34 | 5-6 | E5",
        "MESSAGE (1) bad | nope",
        "MESSAGE OptiTime 1773ms | MaxTime 1970ms",
        "(1) 34 | 5-6 | E5",
        "MESSAGE depth 3 pv",
        "MESSAGE depth 3 pv 7,7 x 8,8",
        "MESSAGE multipv 1",
        "MESSAGE multipv 1 v 10",
        "MESSAGE depth 1 w 50 d 50 tm 7",
        "MESSAGE depth 1 w 105 d -1",
        "MESSAGE pv 7,7",
        "MESSAGE Depth 3 | 7,7 H8",
        "MESSAGE Depth 3 | 7,7 x",
        "MESSAGE (2) 1 | 5-6 | 7,7 8,8 | H8",
        "MESSAGE (1) 1 | 5,6",
        "MESSAGE (1) 1 | x5",
        "MESSAGE (1) +M3 | V 1.5K | 4",
        "MESSAGE Depth 4 | Time 5x",
        "MESSAGE Depth 4 | Time 5min",
        "MESSAGE (1) 34 (W 50.00 D 10.00) | E5",
        "MESSAGE (1) 34 (W, 50.00) | E5",
        "MESSAGE (1) 34 (W 50.00 | E5",
        "MESSAGE [Pondering] Bestline",
        "MESSAGE [Pondering] Bestline H8 H9",
        "MESSAGE [Pondering] (1) +M5 | 10-12 | H8 G8",
        "MESSAGE [Pondering] foo",
        "MESSAGE Bestline 7,7 x",
        "MESSAGE depth 2 n 1e3",
        "MESSAGE depth 2 n -5",
        "MESSAGE depth 2 tm -1",
        "MESSAGE Eval 5 | Depth 3",
        "7,7\t",
        "SWAP ",
    };
    for (const auto& line : corpus) {
        CHECK_MESSAGE(parse::parseGomocupLine(line) == legacy06::parseGomocupLine(line), line);
    }
}

TEST_CASE("gram06_deviation: documented differences from the old parser") {
    // Brief item 2: counts reject NaN and values above the cap and retain exact integers.
    for (const char* line : {"MESSAGE depth 5 n nan", "MESSAGE depth 5 n 9000000000000000001"}) {
        const auto  event = parse::parseGomocupLine(line);
        const auto* info  = std::get_if<InfoEvent>(&event);
        REQUIRE_MESSAGE(info, line);
        CHECK(info->depth == 5);
        CHECK_FALSE(info->nodes);
    }
    const auto  exact = parse::parseGomocupLine("MESSAGE depth 5 n 9007199254740993");
    const auto* info  = std::get_if<InfoEvent>(&exact);
    REQUIRE(info);
    CHECK(info->nodes == 9'007'199'254'740'993);

    // Brief item 3: grammar blanks include CR and LF.
    CHECK(parse::parseGomocupLine("\r7,7") == SearchEvent{BestMoveEvent{{7, 7}}});
    const auto  crDepth = parse::parseGomocupLine("MESSAGE depth\r5");
    const auto* crInfo  = std::get_if<InfoEvent>(&crDepth);
    REQUIRE(crInfo);
    CHECK(crInfo->depth == 5);
}

TEST_CASE("gram06_tokens: an unmatched line keeps its guessed typed tokens") {
    // Brief item 1: ADR-04 rule 4 adds guessed tokens to the raw line.
    for (const char* line : {"OK", "FORBID 0102.", "DEBUG 7,7 12 1.5K"}) {
        const auto  event    = parse::parseGomocupLine(line);
        const auto* unparsed = std::get_if<UnparsedEvent>(&event);
        REQUIRE_MESSAGE(unparsed, line);
        CHECK_MESSAGE(unparsed->line == line, line);
        CHECK_MESSAGE(unparsed->tokens == lex::guessTokens(line), line);
    }
}

TEST_CASE("gram06_bench: parse time per line, old and new, on the Rapfi fixtures") {
    std::vector<std::string> lines;
    for (const auto& line : fixtureLines()) {
        if (!line.starts_with('#')) lines.push_back(line);
    }
    const auto n = lines.size();
    CHECK(n > 0);
    const auto measure = [&](auto parser) {
        constexpr std::size_t rounds   = 200;
        std::size_t           checksum = 0;
        const auto            start    = std::chrono::steady_clock::now();
        for (std::size_t round = 0; round < rounds; ++round) {
            for (const auto& line : lines) checksum += parser(line).index();
        }
        const auto                           elapsed  = std::chrono::steady_clock::now() - start;
        [[maybe_unused]] const volatile auto observed = checksum;
        using Nanoseconds = std::chrono::duration<double, std::chrono::nanoseconds::period>;
        return Nanoseconds{elapsed}.count() / static_cast<double>(n * rounds);
    };
    const auto oldNs = measure(legacy06::parseGomocupLine);
    const auto newNs = measure(parse::parseGomocupLine);
    MESSAGE("lines " << n << ", legacy " << oldNs << " ns/line, shapes " << newNs << " ns/line");
}
