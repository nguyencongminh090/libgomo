#include <doctest.h>

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "gomo/core/line_shape.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/core/token.hpp"

using namespace gomo;
using lex::GuessedToken;
using lex::Token;
using lex::TokenKind;

TEST_CASE("gram04_guess: guessToken follows the order Move, Coord, Int, Count, Double, Text") {
    CHECK(lex::guessToken("7,7,1") ==
          Token{TokenKind::Move, lex::RelativeMove{Coord{7, 7}, lex::Stone::Own}});
    CHECK(lex::guessToken("7,7,2") ==
          Token{TokenKind::Move, lex::RelativeMove{Coord{7, 7}, lex::Stone::Opponent}});
    CHECK(lex::guessToken("7,7,4") == Token{TokenKind::Text, std::string{"7,7,4"}});
    CHECK(lex::guessToken("7,7") == Token{TokenKind::Coord, Coord{7, 7}});
    CHECK(lex::guessToken("15") == Token{TokenKind::Int, std::int64_t{15}});
    CHECK(lex::guessToken("-12") == Token{TokenKind::Int, std::int64_t{-12}});
    CHECK(lex::guessToken("-0") == Token{TokenKind::Int, std::int64_t{0}});
    CHECK(lex::guessToken("1.2M") == Token{TokenKind::Count, std::int64_t{1200000}});
    CHECK(lex::guessToken("12K") == Token{TokenKind::Count, std::int64_t{12000}});
    CHECK(lex::guessToken("0.56") == Token{TokenKind::Double, 0.56});
    CHECK(lex::guessToken("1.5") == Token{TokenKind::Double, 1.5});
    CHECK(lex::guessToken("1e5") == Token{TokenKind::Double, 100000.0});
    CHECK(lex::guessToken("H8") == Token{TokenKind::Text, std::string{"H8"}});
    CHECK(lex::guessToken("+M5") == Token{TokenKind::Text, std::string{"+M5"}});
    CHECK(lex::guessToken("+5") == Token{TokenKind::Text, std::string{"+5"}});
    CHECK(lex::guessToken("10-14") == Token{TokenKind::Text, std::string{"10-14"}});
    CHECK(lex::guessToken("1ms") == Token{TokenKind::Text, std::string{"1ms"}});
    CHECK(lex::guessToken("M") == Token{TokenKind::Text, std::string{"M"}});
    CHECK(lex::guessToken("-1.5K") == Token{TokenKind::Text, std::string{"-1.5K"}});
    CHECK(lex::guessToken("inf") == Token{TokenKind::Text, std::string{"inf"}});
    CHECK(lex::guessToken("OK") == Token{TokenKind::Text, std::string{"OK"}});
}

TEST_CASE("gram04_tokens: guessTokens keeps line order, columns and lengths") {
    const std::string               line = "  OK 7,7  1.2M\r";
    const std::vector<GuessedToken> expected{
        GuessedToken{Token{TokenKind::Text, std::string{"OK"}}, 2, 2},
        GuessedToken{Token{TokenKind::Coord, Coord{7, 7}}, 5, 3},
        GuessedToken{Token{TokenKind::Count, std::int64_t{1200000}}, 10, 4}};
    const std::vector<GuessedToken> got = lex::guessTokens(line);
    REQUIRE(got == expected);
    CHECK(line.substr(got[0].column, got[0].length) == "OK");
    CHECK(line.substr(got[1].column, got[1].length) == "7,7");
    CHECK(line.substr(got[2].column, got[2].length) == "1.2M");

    const std::vector<GuessedToken> depthExpected{
        GuessedToken{Token{TokenKind::Text, std::string{"depth"}}, 0, 5},
        GuessedToken{Token{TokenKind::Text, std::string{"10-14"}}, 6, 5},
        GuessedToken{Token{TokenKind::Text, std::string{"ev"}}, 12, 2},
        GuessedToken{Token{TokenKind::Int, std::int64_t{-34}}, 15, 3}};
    CHECK(lex::guessTokens("depth 10-14 ev -34") == depthExpected);

    CHECK(lex::guessTokens("").empty());
    CHECK(lex::guessTokens(" \t\r").empty());
}

TEST_CASE("gram04_equality: UnparsedEvent compares the line only") {
    CHECK(UnparsedEvent{"x"} == UnparsedEvent{"x", lex::guessTokens("x")});
    CHECK_FALSE(UnparsedEvent{"x"} == UnparsedEvent{"y"});
    CHECK(SearchEvent{UnparsedEvent{"a 1"}} ==
          SearchEvent{UnparsedEvent{"a 1", lex::guessTokens("a 1")}});
    CHECK(UnparsedEvent{"x"}.tokens.empty());
}

TEST_CASE("gram04_fallback: an unmatched line keeps its text and gains guessed tokens") {
    grammar::ShapeSet set;

    const grammar::ShapeResult r1 = set.match("hello 7,7 15");
    CHECK(r1.tier == grammar::Tier::Fallback);
    const auto* u1 = std::get_if<UnparsedEvent>(&r1.event);
    REQUIRE(u1 != nullptr);
    CHECK(u1->line == "hello 7,7 15");
    const std::vector<GuessedToken> expected1{
        GuessedToken{Token{TokenKind::Text, std::string{"hello"}}, 0, 5},
        GuessedToken{Token{TokenKind::Coord, Coord{7, 7}}, 6, 3},
        GuessedToken{Token{TokenKind::Int, std::int64_t{15}}, 10, 2}};
    CHECK(u1->tokens == expected1);

    const grammar::ShapeResult r2 = set.match("  OK\r");
    CHECK(r2.tier == grammar::Tier::Fallback);
    const auto* u2 = std::get_if<UnparsedEvent>(&r2.event);
    REQUIRE(u2 != nullptr);
    CHECK(u2->line == "  OK\r");
    const std::vector<GuessedToken> expected2{
        GuessedToken{Token{TokenKind::Text, std::string{"OK"}}, 2, 2}};
    CHECK(u2->tokens == expected2);

    const grammar::ShapeResult r3 = set.match("");
    CHECK(r3.tier == grammar::Tier::Fallback);
    const auto* u3 = std::get_if<UnparsedEvent>(&r3.event);
    REQUIRE(u3 != nullptr);
    CHECK(u3->line.empty());
    CHECK(u3->tokens.empty());

    grammar::ShapeSet withSwap;
    REQUIRE(withSwap
                .add(grammar::Tier::User,
                     grammar::ShapeBuilder{"swap"}.keyword("SWAP").emit(SwapEvent{}))
                .has_value());
    const grammar::ShapeResult r4 = withSwap.match("SWAP");
    CHECK(r4.tier == grammar::Tier::User);
    CHECK(r4.event == SearchEvent{SwapEvent{}});
}
