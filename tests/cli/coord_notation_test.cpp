// CLI-02: coordinate notation (h8 and x,y) and the shared tokenizer.
#include <doctest.h>

#include <string>
#include <vector>

#include "core/coord_notation.hpp"
#include "core/tokenizer.hpp"

using gomo::Coord;
using gomo::cli::CoordSpec;

TEST_CASE("cli02_coord: letter and x,y forms resolve to core coordinates") {
    struct Row {
        std::string text;
        int         height;
        Coord       expected;
    };
    const std::vector<Row> rows{
        {"h8", 15, {7, 7}},    {"H8", 15, {7, 7}},      {"a1", 15, {0, 14}},
        {"a15", 15, {0, 0}},   {"o15", 15, {14, 0}},    {"i9", 15, {8, 6}},
        {"j10", 19, {9, 9}},   {"z1", 30, {25, 29}},    {"aa1", 30, {26, 29}},
        {"ab30", 30, {27, 0}}, {"7,7", 15, {7, 7}},     {"0,14", 15, {0, 14}},
        {"14,0", 99, {14, 0}}, {"a1024", 1024, {0, 0}}, {"1023,1023", 15, {1023, 1023}},
    };
    for (const Row& row : rows) {
        CAPTURE(row.text);
        const auto coord = gomo::cli::parseCoord(row.text, row.height);
        REQUIRE(coord.has_value());
        CHECK(*coord == row.expected);
    }
}

TEST_CASE("cli02_coord: the spec keeps the typed form until a board height is known") {
    CHECK(gomo::cli::parseCoordSpec("h8") == CoordSpec{CoordSpec::Form::Letter, 7, 8});
    CHECK(gomo::cli::parseCoordSpec("3,4") == CoordSpec{CoordSpec::Form::Xy, 3, 4});
    // A spec off a small board still parses; the game rejects it.
    const auto spec = gomo::cli::parseCoordSpec("h20");
    REQUIRE(spec.has_value());
    CHECK(gomo::cli::resolve(*spec, 15) == Coord{7, -5});
}

TEST_CASE("cli02_coord: column letters include i and continue with aa after z") {
    CHECK(gomo::cli::columnLetters(0) == "a");
    CHECK(gomo::cli::columnLetters(8) == "i");
    CHECK(gomo::cli::columnLetters(25) == "z");
    CHECK(gomo::cli::columnLetters(26) == "aa");
    CHECK(gomo::cli::columnLetters(51) == "az");
    CHECK(gomo::cli::columnLetters(52) == "ba");
    CHECK(gomo::cli::columnLetters(701) == "zz");
    CHECK(gomo::cli::columnLetters(702) == "aaa");
    CHECK(gomo::cli::columnLetters(1023) == "amj");
    CHECK(gomo::cli::formatLetter({7, 7}, 15) == "h8");
    CHECK(gomo::cli::formatLetter({0, 0}, 15) == "a15");
    CHECK(gomo::cli::formatXy({7, 3}) == "7,3");
}

TEST_CASE("cli02_coord: format then parse round-trips every cell") {
    for (const auto& [width, height] :
         std::vector<std::pair<int, int>>{{1, 1}, {15, 15}, {60, 7}}) {
        for (int x = 0; x < width; ++x) {
            for (int y = 0; y < height; ++y) {
                const Coord coord{x, y};
                CAPTURE(x);
                CAPTURE(y);
                CHECK(gomo::cli::parseCoord(gomo::cli::formatLetter(coord, height), height) ==
                      coord);
                CHECK(gomo::cli::parseCoord(gomo::cli::formatXy(coord), height) == coord);
            }
        }
    }
    const Coord corner{1023, 1023};
    CHECK(gomo::cli::parseCoord(gomo::cli::formatLetter(corner, 1024), 1024) == corner);
}

TEST_CASE("cli02_coord: malformed coordinates are rejected") {
    for (const std::string text : {"", "h", "8", "h0", "8h", "h8x", "-1,2", "+1,2", "7,", ",7",
                                   "7,7,7", "1024,0", "0,1024", "h1025", "zzzz1", "a-1", "h 8",
                                   "\xc3\xa9"
                                   "8"}) {
        CAPTURE(text);
        const auto spec = gomo::cli::parseCoordSpec(text);
        REQUIRE_FALSE(spec.has_value());
        CHECK(spec.error().find("bad coordinate") != std::string::npos);
    }
}

TEST_CASE("cli02_token: words carry their start column and lose their quotes") {
    using gomo::cli::Token;
    struct Row {
        std::string        line;
        std::vector<Token> expected;
    };
    const std::vector<Row> rows{
        {"", {}},
        {" \t ", {}},
        {"play  h8", {{"play", 1, false}, {"h8", 7, false}}},
        {"\tgo time=0 ", {{"go", 2, false}, {"time=0", 5, false}}},
        {R"(name="INFO VCTHREAD" x)", {{"name=INFO VCTHREAD", 1, true}, {"x", 22, false}}},
        {R"(regex="^M (\w+) \d")", {{R"(regex=^M (\w+) \d)", 1, true}}},
        {R"("a\"b\\c")", {{R"(a"b\c)", 1, true}}},
        {R"(cmd "" x)", {{"cmd", 1, false}, {"", 5, true}, {"x", 8, false}}},
    };
    for (const Row& row : rows) {
        CAPTURE(row.line);
        const auto tokens = gomo::cli::tokenize(row.line);
        REQUIRE(tokens.has_value());
        CHECK(*tokens == row.expected);
    }
}

TEST_CASE("cli02_token: an unterminated quote is reported at its opening column") {
    const auto tokens = gomo::cli::tokenize(R"(say "hi there)");
    REQUIRE_FALSE(tokens.has_value());
    CHECK(tokens.error() == gomo::cli::ParseError{5, "unterminated quote"});
    const auto escaped = gomo::cli::tokenize(R"(x "a\")");
    REQUIRE_FALSE(escaped.has_value());
    CHECK(escaped.error().column == 3);
}
