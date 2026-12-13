#include <doctest.h>

#include <chrono>
#include <format>
#include <limits>
#include <string>

#include "gomo/core/token.hpp"
#include "gomo/core/value.hpp"

using namespace gomo;
using namespace std::chrono_literals;

TEST_CASE("gram01_lexer: splitLexemes splits at blanks and separators with byte columns") {
    CHECK(lex::splitLexemes("depth 10-14  ev -34") ==
          std::vector<lex::Lexeme>{{"depth", 0}, {"10-14", 6}, {"ev", 13}, {"-34", 16}});
    CHECK(lex::splitLexemes("\t a\r\n") == std::vector<lex::Lexeme>{{"a", 2}});
    CHECK(lex::splitLexemes("").empty());
    CHECK(lex::splitLexemes("  \t").empty());
    CHECK(lex::splitLexemes("W 50.00, D 10.00, S 0.10", ",") ==
          std::vector<lex::Lexeme>{
              {"W", 0}, {"50.00", 2}, {"D", 9}, {"10.00", 11}, {"S", 18}, {"0.10", 20}});
    CHECK(lex::splitLexemes("a,,b", ",") == std::vector<lex::Lexeme>{{"a", 0}, {"b", 3}});
}

TEST_CASE("gram01_lexer: splitFields keeps empty fields; restOfLine keeps inner spacing") {
    CHECK(lex::splitFields("Speed 333K | Depth 5-6 | Eval -170", "|") ==
          std::vector<lex::Lexeme>{{"Speed 333K", 0}, {"Depth 5-6", 13}, {"Eval -170", 25}});
    const auto fields = lex::splitFields("Depth | | ", "|");
    REQUIRE(fields.size() == 3U);
    CHECK(fields[0].text == "Depth");
    CHECK(fields[1].text.empty());
    CHECK(fields[2].text.empty());
    CHECK(lex::splitFields("", "|") == std::vector<lex::Lexeme>{{"", 0}});
    CHECK(lex::splitFields("a=1, b=2", ", ") == std::vector<lex::Lexeme>{{"a=1", 0}, {"b=2", 5}});
    CHECK(lex::splitFields("x", "") == std::vector<lex::Lexeme>{{"x", 0}});
    CHECK(lex::restOfLine("MESSAGE Transposition table cleared.  ", 8) ==
          "Transposition table cleared.");
    CHECK(lex::restOfLine("ERROR a  b", 6) == "a  b");
    CHECK(lex::restOfLine("abc", 3) == "");
    CHECK(lex::restOfLine("abc", 99) == "");
}

TEST_CASE("gram01_int: parseInt reads signed int64 as GTP toNumber does") {
    CHECK(lex::parseInt("0") == 0);
    CHECK(lex::parseInt("42") == 42);
    CHECK(lex::parseInt("-5") == -5);
    CHECK(lex::parseInt("-0") == 0);
    CHECK(lex::parseInt("007") == 7);
    CHECK(lex::parseInt("9223372036854775807") == 9223372036854775807LL);
    for (const char* text :
         {"", "+5", " 5", "5 ", "5.0", "0x5", "1K", "9223372036854775808", "-", "bad"}) {
        INFO(text);
        CHECK_FALSE(lex::parseInt(text));
    }
    CHECK(lex::formatInt(-5) == "-5");
    CHECK(lex::formatInt(0) == "0");
}

TEST_CASE("gram01_int: parseNatural reads unsigned digits that fit int") {
    CHECK(lex::parseNatural("0") == 0);
    CHECK(lex::parseNatural("15") == 15);
    CHECK(lex::parseNatural("2147483647") == 2147483647);
    for (const char* text : {"", "-0", "-1", "+3", "2147483648", "99999999999", "1.0", "3 "}) {
        INFO(text);
        CHECK_FALSE(lex::parseNatural(text));
    }
}

TEST_CASE("gram01_count: plain, suffixed and decimal counts as the Gomocup parser reads them") {
    CHECK(lex::parseCount("373") == 373);
    CHECK(lex::parseCount("0") == 0);
    CHECK(lex::parseCount("1K") == 1000);
    CHECK(lex::parseCount("333K") == 333000);
    CHECK(lex::parseCount("1.2K") == 1200);
    CHECK(lex::parseCount("1.5K") == 1500);
    CHECK(lex::parseCount("1.25M") == 1250000);
    CHECK(lex::parseCount("2.5M") == 2500000);
    CHECK(lex::parseCount("12M") == 12000000);
    CHECK(lex::parseCount("2.4M") == 2400000);
    CHECK(lex::parseCount("1G") == 1000000000);
    CHECK(lex::parseCount("2T") == 2000000000000LL);
    CHECK(lex::parseCount("1.5") == 2);
    CHECK(lex::parseCount("2.5") == 3);
    CHECK(lex::parseCount("0.4") == 0);
    CHECK(lex::parseCount("1e3") == 1000);
    CHECK(lex::parseCount("-0") == 0);
    CHECK(lex::parseCount("9000000000000000000") == 9000000000000000000LL);
}

TEST_CASE("gram01_count: signs, lowercase suffixes, nan and values above 9e18 are rejected") {
    for (const char* text : {"", "K", "-1", "-1K", "+5", "1k", "1m", "1.2.3", "12MM", "nan", "inf",
                             "9000000000000000001", "10000000T", " 1"}) {
        INFO(text);
        CHECK_FALSE(lex::parseCount(text));
    }
}

TEST_CASE("gram01_count: formatCount round-trips exactly") {
    CHECK(lex::formatCount(1250000) == "1250000");
    const std::int64_t counts[] = {0, 1, 373, 1250000, 9007199254740993, 9000000000000000000};
    for (const auto value : counts) { CHECK(lex::parseCount(lex::formatCount(value)) == value); }
}

TEST_CASE("gram01_range: low-high and single numbers; malformed ends are rejected") {
    CHECK(lex::parseRange("10-14") == lex::Range{10, 14});
    CHECK(lex::parseRange("5-6") == lex::Range{5, 6});
    CHECK(lex::parseRange("5") == lex::Range{5, std::nullopt});
    CHECK(lex::parseRange("0-0") == lex::Range{0, 0});
    CHECK(lex::parseRange("14-10") == lex::Range{14, 10});
    for (const char* text :
         {"", "-5", "5-", "5-x", "x-5", "5--6", "1-2-3", "+5", "5-+6", "99999999999", "5 -6"}) {
        INFO(text);
        CHECK_FALSE(lex::parseRange(text));
    }
    CHECK(lex::formatRange({10, 14}) == "10-14");
    CHECK(lex::formatRange({5, std::nullopt}) == "5");
    const lex::Range ranges[] = {{10, 14}, {5, std::nullopt}, {0, 0}};
    for (const auto& range : ranges) { CHECK(lex::parseRange(lex::formatRange(range)) == range); }
}

TEST_CASE("gram01_score: eval and signed mate scores as Rapfi prints them") {
    CHECK(lex::parseScore("34") == Score{Score::Kind::Eval, 34});
    CHECK(lex::parseScore("-34") == Score{Score::Kind::Eval, -34});
    CHECK(lex::parseScore("0") == Score{Score::Kind::Eval, 0});
    CHECK(lex::parseScore("-0") == Score{Score::Kind::Eval, 0});
    CHECK(lex::parseScore("+M5") == Score{Score::Kind::MateIn, 5});
    CHECK(lex::parseScore("-M3") == Score{Score::Kind::MatedIn, 3});
    CHECK(lex::parseScore("+M0") == Score{Score::Kind::MateIn, 0});
    for (const char* text : {"+5", "", "M5", "+M", "-M", "+m5", "+M-1", "+M+1", "+M5x", "34.5",
                             "bad", "2147483648", "+M2147483648"}) {
        INFO(text);
        CHECK_FALSE(lex::parseScore(text));
    }
    CHECK(lex::formatScore({Score::Kind::Eval, -34}) == "-34");
    CHECK(lex::formatScore({Score::Kind::MateIn, 5}) == "+M5");
    CHECK(lex::formatScore({Score::Kind::MatedIn, 3}) == "-M3");
    const Score scores[] = {{Score::Kind::Eval, -34},
                            {Score::Kind::Eval, 0},
                            {Score::Kind::MateIn, 5},
                            {Score::Kind::MatedIn, 3},
                            {Score::Kind::MateIn, 0}};
    for (const auto& score : scores) { CHECK(lex::parseScore(lex::formatScore(score)) == score); }
}

TEST_CASE("gram01_coord: x,y points accept what a Gomocup move line accepts") {
    CHECK(lex::parseCoord("7,7") == Coord{7, 7});
    CHECK(lex::parseCoord("0,14") == Coord{0, 14});
    CHECK(lex::parseCoord("1,1") == Coord{1, 1});
    for (const char* text : {"-1,3", "3,-1", "a,b", "3,", ",3", "3,4,5", "+3,4", "99999999999,1",
                             "3, 4", "7,7 8,8", "0,14\r", "H8", "", ","}) {
        INFO(text);
        CHECK_FALSE(lex::parseCoord(text));
    }
    CHECK(lex::formatCoord({7, 7}) == "7,7");
    const Coord points[] = {{0, 0}, {7, 7}, {0, 14}, {2147483647, 1}};
    for (const auto point : points) { CHECK(lex::parseCoord(lex::formatCoord(point)) == point); }
}

TEST_CASE("gram01_label: letter and 1-based row labels from Rapfi PV lines") {
    CHECK(lex::parseLabel("A1") == Coord{0, 0});
    CHECK(lex::parseLabel("H8") == Coord{7, 7});
    CHECK(lex::parseLabel("H9") == Coord{7, 8});
    CHECK(lex::parseLabel("E5") == Coord{4, 4});
    CHECK(lex::parseLabel("B2") == Coord{1, 1});
    CHECK(lex::parseLabel("I9") == Coord{8, 8});
    CHECK(lex::parseLabel("I10") == Coord{8, 9});
    CHECK(lex::parseLabel("J9") == Coord{9, 8});
    CHECK(lex::parseLabel("H7") == Coord{7, 6});
    CHECK(lex::parseLabel("G8") == Coord{6, 7});
    CHECK(lex::parseLabel("Z26") == Coord{25, 25});
    for (const char* text : {"H", "H0", "h8", "AA3", "H+8", "H-8", "8H", "H8 ", "H99999999999",
                             "7,7", "", "@1", "[1"}) {
        INFO(text);
        CHECK_FALSE(lex::parseLabel(text));
    }
    CHECK(lex::formatLabel({7, 7}) == "H8");
    CHECK(lex::formatLabel({8, 8}) == "I9");
    CHECK_FALSE(lex::formatLabel({26, 0}));
    CHECK_FALSE(lex::formatLabel({0, -1}));
    CHECK_FALSE(lex::formatLabel({-1, 0}));
    CHECK_FALSE(lex::formatLabel({0, 2147483647}));
    for (int x = 0; x < 26; ++x) {
        for (int y = 0; y < 30; ++y) {
            const Coord point{x, y};
            const auto  label = lex::formatLabel(point);
            REQUIRE(label);
            CHECK(lex::parseLabel(*label) == point);
        }
    }
}

TEST_CASE("gram01_move: x,y,c board records with relative colour") {
    CHECK(lex::parseMove("7,7,1") == lex::RelativeMove{{7, 7}, lex::Stone::Own});
    CHECK(lex::parseMove("8,7,2") == lex::RelativeMove{{8, 7}, lex::Stone::Opponent});
    CHECK(lex::parseMove("0,0,3") == lex::RelativeMove{{0, 0}, lex::Stone::Wall});
    CHECK(lex::parseMove("14,3,3") == lex::RelativeMove{{14, 3}, lex::Stone::Wall});
    for (const char* text : {"7,7", "7,7,0", "7,7,4", "7,7,01", "7,7,1,1", "-1,7,1", "7,7,", ",7,1",
                             "7,7,x", "7, 7,1", ""}) {
        INFO(text);
        CHECK_FALSE(lex::parseMove(text));
    }
    CHECK(lex::formatMove({{7, 7}, lex::Stone::Own}) == "7,7,1");
    CHECK(lex::formatMove({{0, 0}, lex::Stone::Wall}) == "0,0,3");
    const Coord points[] = {{0, 0}, {7, 7}, {14, 3}};
    for (const auto point : points) {
        for (const auto stone : {lex::Stone::Own, lex::Stone::Opponent, lex::Stone::Wall}) {
            const lex::RelativeMove move{point, stone};
            CHECK(lex::parseMove(lex::formatMove(move)) == move);
        }
    }
}

TEST_CASE("gram01_rate: percent rates convert to 0..1 and out-of-range values are rejected") {
    CHECK(lex::parsePercentRate("50.00") == 0.5);
    CHECK(lex::parsePercentRate("10.00") == doctest::Approx(0.1));
    CHECK(lex::parsePercentRate("45.25") == doctest::Approx(0.4525));
    CHECK(lex::parsePercentRate("5.50") == doctest::Approx(0.055));
    CHECK(lex::parsePercentRate("61.25") == doctest::Approx(0.6125));
    CHECK(lex::parsePercentRate("12.50") == 0.125);
    CHECK(lex::parsePercentRate("0") == 0.0);
    CHECK(lex::parsePercentRate("100") == 1.0);
    CHECK(lex::parsePercentRate("1e2") == 1.0);
    for (const char* text : {"105.00", "120.00", "100.01", "-1.00", "-2.00", "-0", "+5", "50%",
                             "nan", "inf", "", "5 0"}) {
        INFO(text);
        CHECK_FALSE(lex::parsePercentRate(text));
    }
    CHECK(lex::formatPercentRate(0.5) == "50");
}

TEST_CASE("gram01_rate: unit rates stay in 0..1") {
    CHECK(lex::parseUnitRate("0.56") == 0.56);
    CHECK(lex::parseUnitRate("0.5") == 0.5);
    CHECK(lex::parseUnitRate("0") == 0.0);
    CHECK(lex::parseUnitRate("1") == 1.0);
    CHECK(lex::parseUnitRate("0.0") == 0.0);
    for (const char* text : {"1.05", "-0.01", "-0", "nan", "inf", "", "+0.5"}) {
        INFO(text);
        CHECK_FALSE(lex::parseUnitRate(text));
    }
    CHECK(lex::formatUnitRate(0.25) == "0.25");
}

TEST_CASE("gram01_rate: rates round-trip") {
    for (const double rate : {0.0, 0.25, 0.5, 1.0}) {
        CHECK(lex::parsePercentRate(lex::formatPercentRate(rate)) == rate);
        CHECK(lex::parseUnitRate(lex::formatUnitRate(rate)) == rate);
    }
    CHECK(lex::parsePercentRate(lex::formatPercentRate(0.4525)) == doctest::Approx(0.4525));
}

TEST_CASE("gram01_double: decimal doubles need a digit, so inf and nan are rejected") {
    CHECK(lex::parseDouble("0.5") == 0.5);
    CHECK(lex::parseDouble("-1.5") == -1.5);
    CHECK(lex::parseDouble("25") == 25.0);
    CHECK(lex::parseDouble("1e3") == 1000.0);
    CHECK(lex::parseDouble(".5") == 0.5);
    CHECK(lex::parseDouble("10001") == 10001.0);
    CHECK(lex::parseDouble("-1") == -1.0);
    for (const char* text : {"", "inf", "-inf", "nan", "+1", " 1", "1.5x", "nope", "1e999"}) {
        INFO(text);
        CHECK_FALSE(lex::parseDouble(text));
    }
    CHECK(lex::formatDouble(0.1) == "0.1");
    CHECK(lex::formatDouble(1e3) == "1000");
    for (const double value : {0.1, -1.5, 1e-7, 12345.678, 1e300}) {
        CHECK(lex::parseDouble(lex::formatDouble(value)) == value);
    }
}

TEST_CASE("double tokens preserve default formatting at binary64 extremes") {
    using Limits = std::numeric_limits<double>;
    for (double value : {-0.0, 1e5, 1e-5, Limits::denorm_min(), Limits::min(), Limits::max(),
                         Limits::lowest(), Limits::infinity(), Limits::quiet_NaN()}) {
        CHECK(lex::formatDouble(value) == std::format("{}", value));
    }
}

TEST_CASE("gram01_duration: ms, s, min and h suffixes as Rapfi prints them") {
    CHECK(lex::parseDuration("1ms") == 1ms);
    CHECK(lex::parseDuration("3ms") == 3ms);
    CHECK(lex::parseDuration("12s") == 12000ms);
    CHECK(lex::parseDuration("3min") == 180000ms);
    CHECK(lex::parseDuration("2h") == 7200000ms);
    CHECK(lex::parseDuration("0s") == 0ms);
    CHECK(lex::parseDuration("873ms") == 873ms);
    for (const char* text : {"ms", "s", "5", "5m", "1.5s", "-1s", "+1s", "5 ms", "", "5sec"}) {
        INFO(text);
        CHECK_FALSE(lex::parseDuration(text));
    }
    CHECK(lex::formatDuration(180000ms) == "180000ms");
    for (const auto duration : {0ms, 1ms, 180000ms, 7200000ms}) {
        CHECK(lex::parseDuration(lex::formatDuration(duration)) == duration);
    }
}

TEST_CASE("gram01_token: parseToken dispatches by kind and Text keeps the text") {
    struct Example {
        lex::TokenKind  kind;
        const char*     text;
        lex::TokenValue value;
        const char*     invalid;
    };
    const Example examples[] = {
        {lex::TokenKind::Int, "15", std::int64_t{15}, "+15"},
        {lex::TokenKind::Natural, "15", std::int64_t{15}, "-1"},
        {lex::TokenKind::Count, "15", std::int64_t{15}, "1m"},
        {lex::TokenKind::Range, "10-14", lex::Range{10, 14}, "10-"},
        {lex::TokenKind::Score, "+M5", Score{Score::Kind::MateIn, 5}, "M5"},
        {lex::TokenKind::Coord, "7,7", Coord{7, 7}, "H8"},
        {lex::TokenKind::Label, "H8", Coord{7, 7}, "7,7"},
        {lex::TokenKind::Move, "7,7,1", lex::RelativeMove{{7, 7}, lex::Stone::Own}, "7,7,4"},
        {lex::TokenKind::PercentRate, "50", 0.5, "105"},
        {lex::TokenKind::UnitRate, "0.25", 0.25, "1.05"},
        {lex::TokenKind::Double, "15", 15.0, "inf"},
        {lex::TokenKind::Duration, "3min", 180000ms, "3m"},
    };
    for (const auto& example : examples) {
        INFO(example.text);
        INFO(example.invalid);
        CHECK(lex::parseToken(example.kind, example.text) ==
              lex::Token{example.kind, example.value});
        CHECK_FALSE(lex::parseToken(example.kind, example.invalid));
    }
    CHECK(lex::parseToken(lex::TokenKind::Count, "1.2M") ==
          lex::Token{lex::TokenKind::Count, std::int64_t{1200000}});
    CHECK(lex::parseToken(lex::TokenKind::Text, "15") ==
          lex::Token{lex::TokenKind::Text, std::string{"15"}});
    CHECK(lex::parseToken(lex::TokenKind::Text, "") ==
          lex::Token{lex::TokenKind::Text, std::string{}});
    std::string text  = " a b ";
    const auto  token = lex::parseToken(lex::TokenKind::Text, text);
    text[1]           = 'z';
    CHECK(token == lex::Token{lex::TokenKind::Text, std::string{" a b "}});
}

TEST_CASE("gram01_token: formatToken inverts parseToken and refuses a mismatched value") {
    struct Example {
        lex::TokenKind kind;
        const char*    text;
    };
    const Example examples[] = {
        {lex::TokenKind::Int, "-15"},        {lex::TokenKind::Natural, "15"},
        {lex::TokenKind::Count, "1200000"},  {lex::TokenKind::Range, "10-14"},
        {lex::TokenKind::Score, "+M5"},      {lex::TokenKind::Coord, "7,7"},
        {lex::TokenKind::Label, "H8"},       {lex::TokenKind::Move, "7,7,1"},
        {lex::TokenKind::PercentRate, "50"}, {lex::TokenKind::UnitRate, "0.25"},
        {lex::TokenKind::Double, "0.1"},     {lex::TokenKind::Duration, "180000ms"},
        {lex::TokenKind::Text, " a b "},
    };
    for (const auto& [kind, text] : examples) {
        INFO(text);
        const auto token = lex::parseToken(kind, text);
        REQUIRE(token);
        const auto formatted = lex::formatToken(*token);
        REQUIRE(formatted);
        CHECK(lex::parseToken(kind, *formatted) == token);
    }
    CHECK_FALSE(lex::formatToken({lex::TokenKind::Int, std::string{"x"}}));
    CHECK_FALSE(lex::formatToken({lex::TokenKind::Label, Coord{26, 0}}));
    const lex::Token first{lex::TokenKind::Int, std::int64_t{15}};
    const lex::Token second{lex::TokenKind::Int, std::int64_t{15}};
    CHECK(first == second);
}

TEST_CASE("gram01_value: formatters print what format(Value) prints") {
    const std::int64_t values[] = {0, -5, 42, 9223372036854775807LL};
    for (const auto value : values) {
        CHECK(lex::formatInt(value) == format(Value{std::int64_t{value}}));
    }
    for (const double value : {0.1, 2.5, -3.0, 1e20}) {
        CHECK(lex::formatDouble(value) == format(Value{value}));
    }
    const Coord points[] = {{0, 0}, {7, 7}, {14, 3}};
    for (const auto point : points) { CHECK(lex::formatCoord(point) == format(Value{point})); }
    CHECK(format(Value{true}) == "1");
}

TEST_CASE("wkr05_score: MateUnknown and MatedUnknown parse, format and round-trip") {
    CHECK(lex::parseScore("+M*") == Score{Score::Kind::MateUnknown, 0});
    CHECK(lex::parseScore("-M*") == Score{Score::Kind::MatedUnknown, 0});
    CHECK(lex::parseScore("+M3") == Score{Score::Kind::MateIn, 3});
    CHECK(lex::parseScore("-M2") == Score{Score::Kind::MatedIn, 2});
    CHECK(lex::parseScore("-61") == Score{Score::Kind::Eval, -61});
    for (const char* bad : {"+M**", "-M**", "+M*1", "-M*x", "M*", "+m*", "-m*"}) {
        INFO(bad);
        CHECK_FALSE(lex::parseScore(bad));
    }
    CHECK(lex::formatScore(Score{Score::Kind::MateUnknown, 0}) == "+M*");
    CHECK(lex::formatScore(Score{Score::Kind::MatedUnknown, 0}) == "-M*");
    CHECK(lex::formatScore(Score{Score::Kind::MateUnknown, 99}) == "+M*");
    CHECK(lex::formatScore(Score{Score::Kind::MatedUnknown, 99}) == "-M*");
    for (const Score score : {Score{Score::Kind::MateUnknown}, Score{Score::Kind::MatedUnknown}}) {
        CHECK(lex::parseScore(lex::formatScore(score)) == score);
    }
    const auto tok = lex::parseToken(lex::TokenKind::Score, "+M*");
    REQUIRE(tok);
    CHECK(lex::formatToken(*tok) == "+M*");
}
