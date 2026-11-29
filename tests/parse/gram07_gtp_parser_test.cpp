// GRAM-07: the GTP parsers on the lexical units give the same result as the frozen copy of the
// parsers before the port (legacy_gtp_parser.cpp) for every corpus line and board.
#include <doctest.h>

#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gomo/parse/gtp_parser.hpp"
#include "legacy_gtp_parser.hpp"

using namespace gomo;

namespace {

constexpr std::pair<int, int> kBoards[] = {{15, 15}, {19, 19}, {15, 10}, {26, 26},
                                           {625, 3}, {626, 3}, {0, 5}};

// Every data line of a GTP fixture (lines starting with `#` are comments).
std::vector<std::string> fixtureLines(const std::string& name) {
    std::ifstream in(std::string{GOMO_GTP_FIXTURE_DIR} + "/" + name);
    REQUIRE(in.good());
    std::vector<std::string> lines;
    std::string              line;
    while (std::getline(in, line))
        if (!line.empty() && line.front() != '#') lines.push_back(line);
    return lines;
}

std::string boardText(std::pair<int, int> board) {
    return std::to_string(board.first) + "x" + std::to_string(board.second);
}

// The InfoEvent of `line` on 15x15; fails the test case when the line is not one.
InfoEvent infoOf(std::string_view line) {
    SearchEvent event = parse::parseGtpAnalyzeLine(line, 15, 15);
    const auto* info  = std::get_if<InfoEvent>(&event);
    REQUIRE_MESSAGE(info, line);
    return *info;
}

bool unparsed(std::string_view line) {
    return std::holds_alternative<UnparsedEvent>(parse::parseGtpAnalyzeLine(line, 15, 15));
}

}  // namespace

TEST_CASE("gram07_parse_analyze: analyze lines give the old parser's event on every board") {
    std::vector<std::string> corpus = {
        // tests/parse/gtp_parser_test.cpp
        "info move H8 visits 5 pv H8 pass G7",
        "",
        "hello",
        "info",
        "info move H8 pv H8 Z99",
        "info visits many pv H8",
        "info move H8 pv I5",
        "info move H8 visits 120 pv H8",
        "info move H8 visits 120 pv H8 info move G8 visits 50 pv G8",
        "info move G8 visits 40 order 1 pv G8 info move H8 visits 120 order 0 pv H8 J9",
        "info move G8 visits 40 order 1 pv G8",
        "info move pass visits 10 utility 0.0 winrate 0.5 scoreMean 25 scoreLead 25 "
        "isSymmetryOf H8 order 0 pv H8 pvEdgeVisits 10",
        "info move H8 visits 10 utility 0.1 winrate 1.05 pv H8",
        "info move H8 visits 10 utility 0.1 winrate -0.01 pv H8",
        "info move H8 visits 10 winrate 10001 pv H8",
        "info move H8 visits 10 winrate -1 pv H8",
        "info move H8 visits 10 winrate 0 pv H8 info move G8 visits 5 winrate 10000 pv G8",
        "info move H8 visits 120 order 0 pv H8 info move G8 visits bad pv G8 "
        "info move F8 visits 10 order 2 pv F8",
        "info move H8 visits 120 pv H8 info move G8 visits 50 pv G8 info move Z99 pv Z99",
        "info move H8 visits 120 pv H8 info",
        "not an info line",
        "info move Z99 visits 10 pv H8 info move G8 visits 5 pv G8",
        "info move H8 visits bad pv H8 info move G8 visits 5 pv G8",
        "info move H8 order -1 pv H8",
        "info move H8 winrate nope pv H8",
        "info move H8 visits -3 pv H8",
        "info pv ",
        "info visits ",
        // say() lines of tests/gtp/gtp_engine_test.cpp
        "info move H8 visits 120 winrate 5600 prior 3100 order 0 pv H8 G7 J9",
        "info move H8 visits 240 winrate 5600 prior 3100 order 0 pv H8 G7 J9",
        "info move H8 visits 999 order 0 pv H8",
        "info move H8 visits 1 order 0 pv H8",
        "info move H8 visits 120 utility 0.12 winrate 0.56 scoreMean 20 scoreLead 20 "
        "order 0 pv H8 G7 pvVisits 120 60 "
        "info move J9 visits 40 utility 0.02 winrate 0.51 order 1 pv J9",
        "info move H8 visits 120 order 0 pv H8",
        // GRAM-07 number and head pairs
        "info move H8 visits 3 winrate inf pv H8",
        "info move H8 visits 3 winrate nan pv H8",
        "info move H8 order -0 pv H8",
        "info move H8 order 2147483647 pv H8",
        "info move H8 order 99999999999 pv H8",
        "info move H8 order 2147483646 pv H8",
        "info move H8 visits 1.5K pv H8",
        "info move H8 visits -3 pv H8",
        "info move H8 visits 9223372036854775808 pv H8",
        "info move H8 visits 9223372036854775807 pv H8",
        "info\tmove H8 visits 1 order 0 pv H8",
        " info move H8 visits 1",
        "infos move H8",
        // GRAM-07 extra lines
        "info ",
        "info move H8 utility",
        "info move H8 visits",
        "info move H8 weight",
        "info pv",
        "info move pass",
        "info move resign visits 3",
        "info move (7,7) visits 3 pv (7,7) (8,8)",
        "info move H8 pv H8 pass G7",
        "info move H8 visits 3 winrate 1e-3 utility 1",
        "info move H8 visits 3 winrate -0 pv H8",
        "info move H8 visits 3 winrate -inf pv H8",
        "info move H8 visits 1 winrate 0.5 utility 0.1 pv H8 G7 pvVisits 3 x info move G8 visits 2",
        "info move H8 visits 3 info info move G8 visits 1",
    };
    for (const char* fixture : {"kata_analyze.txt", "lz_analyze.txt"}) {
        for (std::string& line : fixtureLines(fixture)) corpus.push_back(std::move(line));
    }

    for (const std::string& line : corpus) {
        for (const auto& board : kBoards) {
            const SearchEvent now = parse::parseGtpAnalyzeLine(line, board.first, board.second);
            const SearchEvent old = legacy07::parseGtpAnalyzeLine(line, board.first, board.second);
            CHECK_MESSAGE(now == old, "'" << line << "' on " << boardText(board));
        }
    }
}

TEST_CASE("gram07_parse_vertex: vertices give the old result on every board") {
    const std::vector<std::string_view> vertices = {"D4",
                                                    "j10",
                                                    "AA3",
                                                    "Az3",
                                                    "AI3",
                                                    "I5",
                                                    "pass",
                                                    "PASS",
                                                    "pss",
                                                    "resign",
                                                    "(0,0)",
                                                    "(-0,3)",
                                                    "(14,14)",
                                                    "(15,0)",
                                                    "(-1,2)",
                                                    "(2147483648,1)",
                                                    "(1,2 1,2)",
                                                    "( 1,2)",
                                                    "(1, 2)",
                                                    " D4 ",
                                                    "D4\r",
                                                    "D0",
                                                    "D-1",
                                                    "D+1",
                                                    "D99999999999",
                                                    "D16",
                                                    "Z1",
                                                    "A",
                                                    "",
                                                    "  ",
                                                    "(,)",
                                                    "(1,)",
                                                    "AAA1",
                                                    "a1"};
    for (std::string_view vertex : vertices) {
        for (const auto& board : kBoards) {
            const auto now = parse::parseGtpVertex(vertex, board.first, board.second);
            const auto old = legacy07::parseGtpVertex(vertex, board.first, board.second);
            CHECK_MESSAGE(now == old, "'" << vertex << "' on " << boardText(board));
        }
    }
}

TEST_CASE("gram07_parse_header: response headers give the old result") {
    const std::vector<std::string_view> headers = {
        "=",    "?",   "= ",   "=1",     "=12 x",          "?3 err", "=1234567890", "=123456789 ok",
        "== x", "=x",  "=\tx", "=  two", "= trailing  \t", "",       "x=1",         "=-1",
        "=+1",  "=1\r"};
    for (std::string_view header : headers) {
        const auto now = parse::parseGtpResponseHeader(header);
        const auto old = legacy07::parseGtpResponseHeader(header);
        CHECK_MESSAGE(now == old, "'" << header << "'");
    }
}

TEST_CASE("gram07_parse_numbers: GTP number rules kept against the GRAM-01 units") {
    // An inf or nan winrate still reads (lex::parseDouble would reject it); the range check
    // drops it, so the entry stays valid without a winrate.
    for (std::string_view line :
         {"info move H8 visits 3 winrate inf pv H8", "info move H8 visits 3 winrate nan pv H8"}) {
        const InfoEvent info = infoOf(line);
        REQUIRE(info.candidates.size() == 1);
        CHECK(info.candidates[0].move == Coord{7, 7});
        CHECK_FALSE(info.candidates[0].winrate);
    }

    // `-0` is an Int, not a Natural: order 0, so rank 1.
    CHECK(infoOf("info move H8 order -0 pv H8").candidates.at(0).rank == 1);
    // INT_MAX has no int rank (INT_MAX + 1); larger values do not fit either.
    CHECK(unparsed("info move H8 order 2147483647 pv H8"));
    CHECK(unparsed("info move H8 order 99999999999 pv H8"));
    CHECK(infoOf("info move H8 order 2147483646 pv H8").candidates.at(0).rank == 2147483647);

    // Visits are Int, not Count: a suffix, a sign or a value beyond int64 is malformed.
    CHECK(unparsed("info move H8 visits 1.5K pv H8"));
    CHECK(unparsed("info move H8 visits -3 pv H8"));
    CHECK(unparsed("info move H8 visits 9223372036854775808 pv H8"));
    CHECK(infoOf("info move H8 visits 9223372036854775807 pv H8").candidates.at(0).visits ==
          std::int64_t{9223372036854775807});

    // The head is the first blank-separated word, exactly `info`.
    CHECK_FALSE(unparsed("info\tmove H8 visits 1 order 0 pv H8"));
    CHECK_FALSE(unparsed(" info move H8 visits 1"));
    CHECK(unparsed("infos move H8"));
    CHECK(unparsed("info"));
    CHECK(unparsed(""));

    // The machine form reads Int coordinates: `-0` is 0; beyond int is off the board.
    CHECK(parse::parseGtpVertex("(-0,3)", 15, 15) == parse::GtpVertex{Coord{0, 3}});
    for (std::string_view off :
         {"(2147483648,1)", "(15,0)", "D0", "D16", "D-1", "D+1", "D99999999999"}) {
        CHECK_MESSAGE(!parse::parseGtpVertex(off, 15, 15), off);
    }
    // Surrounding blanks are trimmed, a CR included.
    CHECK(parse::parseGtpVertex(" D4 ", 15, 15) == parse::GtpVertex{Coord{3, 11}});
    CHECK(parse::parseGtpVertex("D4\r", 15, 15) == parse::GtpVertex{Coord{3, 11}});

    // A header id is a Natural of at most 9 digits; the body keeps inner blanks only.
    const auto id = parse::parseGtpResponseHeader("=123456789 ok");
    REQUIRE(id);
    CHECK(id->ok);
    CHECK(id->id == 123456789);
    CHECK(id->body == "ok");
    CHECK_FALSE(parse::parseGtpResponseHeader("=1234567890"));
    CHECK(parse::parseGtpResponseHeader("=  two")->body == " two");
    CHECK(parse::parseGtpResponseHeader("= trailing  \t")->body == "trailing");
}
