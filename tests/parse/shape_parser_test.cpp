#include <doctest.h>

#include <string>
#include <utility>

#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/parse/shape_parser.hpp"

using namespace gomo;
using grammar::ShapeBuilder;
using grammar::ShapeMatch;
using grammar::ShapeSet;
using grammar::Tier;
using lex::TokenKind;

namespace {

// Terminal: move and swap; Builtin: message.
ShapeSet makeSet() {
    ShapeSet set;
    REQUIRE(set.add(Tier::Terminal,
                    ShapeBuilder{"move"}.slot("at", TokenKind::Coord).map([](const ShapeMatch& m) {
                        return SearchEvent{BestMoveEvent{*m.get<Coord>("at")}};
                    }))
                .has_value());
    REQUIRE(set.add(Tier::Terminal, ShapeBuilder{"swap"}.keyword("SWAP").emit(SwapEvent{}))
                .has_value());
    REQUIRE(set.add(Tier::Builtin, ShapeBuilder{"message"}
                                       .keyword("MESSAGE")
                                       .slot("text", TokenKind::Text)
                                       .map([](const ShapeMatch& m) {
                                           return SearchEvent{
                                               MessageEvent{*m.get<std::string>("text")}};
                                       }))
                .has_value());
    return set;
}

}  // namespace

TEST_CASE("gram02_compile: a compiled set answers like the set; unmatched lines stay unparsed") {
    const parse::LineParser p = parse::compileShapes(makeSet());
    CHECK(p("7,7") == SearchEvent{BestMoveEvent{Coord{7, 7}}});
    CHECK(p("SWAP") == SearchEvent{SwapEvent{}});
    CHECK(p("MESSAGE hi") == SearchEvent{MessageEvent{"hi"}});
    CHECK(p("zzz") == SearchEvent{UnparsedEvent{"zzz"}});
}

TEST_CASE("gram02_compile: a copy of the parser outlives the scope of the original") {
    parse::LineParser copy;
    {
        const parse::LineParser p = parse::compileShapes(makeSet());
        copy                      = p;
    }
    REQUIRE(static_cast<bool>(copy));
    CHECK(copy("7,7") == SearchEvent{BestMoveEvent{Coord{7, 7}}});
    CHECK(copy("zzz") == SearchEvent{UnparsedEvent{"zzz"}});
}

TEST_CASE("gram02_chain: a compiled user set runs before the chain's fallback parser") {
    ShapeSet userOnly;
    REQUIRE(userOnly
                .add(Tier::User, ShapeBuilder{"user"}
                                     .keyword("MESSAGE")
                                     .slot("text", TokenKind::Text)
                                     .emit(CustomEvent{"user", {}}))
                .has_value());
    const parse::LineParser p =
        parse::chainParsers(parse::compileShapes(std::move(userOnly)), parse::parseGomocupLine);
    CHECK(p("MESSAGE hi") == SearchEvent{CustomEvent{"user", {}}});
    CHECK(p("SWAP") == SearchEvent{SwapEvent{}});
    CHECK(p("zzz") == SearchEvent{UnparsedEvent{"zzz"}});
}

TEST_CASE("gram02_chain: parserShape treats an UnparsedEvent answer as no match") {
    ShapeSet set;
    REQUIRE(
        set.add(Tier::Builtin, parse::parserShape("gomocup", parse::parseGomocupLine)).has_value());

    const grammar::ShapeResult best = set.match("7,7");
    CHECK(best.event == SearchEvent{BestMoveEvent{Coord{7, 7}}});
    CHECK(best.tier == Tier::Builtin);
    CHECK(best.index == 0U);

    const grammar::ShapeResult garbage = set.match("garbage");
    CHECK(garbage.event == SearchEvent{UnparsedEvent{"garbage"}});
    CHECK(garbage.tier == Tier::Fallback);
}

TEST_CASE("gram02_chain: parserShape with an empty parser is rejected") {
    const grammar::LineShape empty = parse::parserShape("e", {});
    CHECK_FALSE(grammar::checkShape(empty).has_value());
    ShapeSet set;
    CHECK_FALSE(set.add(Tier::Builtin, empty).has_value());
    CHECK(set.size(Tier::Builtin) == 0U);
}
