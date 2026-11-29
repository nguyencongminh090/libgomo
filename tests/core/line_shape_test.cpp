#include <doctest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "gomo/core/line_shape.hpp"

using namespace gomo;
using grammar::HeadKind;
using grammar::LineShape;
using grammar::ShapeBuilder;
using grammar::ShapeMatch;
using grammar::ShapeSet;
using grammar::Tier;
using lex::TokenKind;

namespace {

LineShape moveShape() {
    return ShapeBuilder{"move"}.slot("at", TokenKind::Coord).map([](const ShapeMatch& m) {
        return SearchEvent{BestMoveEvent{*m.get<Coord>("at")}};
    });
}

LineShape swapShape() { return ShapeBuilder{"swap"}.keyword("SWAP").emit(SwapEvent{}); }

LineShape errorShape() {
    return ShapeBuilder{"error"}
        .keyword("ERROR")
        .slot("text", TokenKind::Text)
        .map([](const ShapeMatch& m) {
            return SearchEvent{ErrorEvent{*m.get<std::string>("text")}};
        });
}

LineShape messageShape() {
    return ShapeBuilder{"message"}
        .keyword("MESSAGE")
        .slot("text", TokenKind::Text)
        .map([](const ShapeMatch& m) {
            return SearchEvent{MessageEvent{*m.get<std::string>("text")}};
        });
}

LineShape aboutShape() {
    return ShapeBuilder{"about"}
        .prefix("name=")
        .slot("rest", TokenKind::Text)
        .map([](const ShapeMatch& m) {
            return SearchEvent{
                CustomEvent{"about", {{"rest", Value{*m.get<std::string>("rest")}}}}};
        });
}

LineShape pairShape() {
    return ShapeBuilder{"pair"}
        .keyword("pair")
        .separators(",")
        .slot("a", TokenKind::Int)
        .slot("b", TokenKind::Int)
        .map([](const ShapeMatch& m) {
            return SearchEvent{CustomEvent{"pair",
                                           {{"a", Value{*m.get<std::int64_t>("a")}},
                                            {"b", Value{*m.get<std::int64_t>("b")}}}}};
        });
}

LineShape nodesShape() {
    return ShapeBuilder{"nodes"}
        .keyword("n")
        .slot("v", TokenKind::Count)
        .emit(CustomEvent{"nodes", {}});
}

LineShape startShape() {
    return ShapeBuilder{"start"}
        .keyword("START")
        .slot("v", TokenKind::Int)
        .emit(CustomEvent{"start", {}});
}

// A user shape that emits CustomEvent{tag} for any line its pattern matches.
LineShape userKeyword(std::string keyword, std::string tag) {
    return ShapeBuilder{"user"}.keyword(std::move(keyword)).emit(CustomEvent{std::move(tag), {}});
}

bool matches(const LineShape& shape, std::string_view line) {
    return grammar::matchShape(shape, line).has_value();
}

// The event `shape` gives for `line` when it is the only shape of a set.
SearchEvent parseWith(const LineShape& shape, std::string_view line) {
    ShapeSet set;
    REQUIRE(set.add(Tier::User, shape).has_value());
    return set.parse(line);
}

std::string_view trimmed(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

// Rejected by checkShape and by add in every tier, which then keeps its size.
void checkRejected(const LineShape& shape) {
    CHECK_FALSE(grammar::checkShape(shape).has_value());
    ShapeSet set;
    for (const Tier tier : {Tier::Terminal, Tier::User, Tier::Builtin}) {
        CHECK_FALSE(set.add(tier, shape).has_value());
        CHECK(set.size(tier) == 0U);
    }
}

std::optional<SearchEvent> noMatch(std::string_view) { return std::nullopt; }

// Terminal: move, swap, error; Builtin: message; User 0 (added first): a catch-all.
ShapeSet tierSet(bool withUser) {
    ShapeSet set;
    if (withUser) {
        REQUIRE(
            set.add(Tier::User,
                    ShapeBuilder{"all"}.slot("t", TokenKind::Text).emit(CustomEvent{"user", {}}))
                .has_value());
    }
    REQUIRE(set.add(Tier::Terminal, moveShape()).has_value());
    REQUIRE(set.add(Tier::Terminal, swapShape()).has_value());
    REQUIRE(set.add(Tier::Terminal, errorShape()).has_value());
    REQUIRE(set.add(Tier::Builtin, messageShape()).has_value());
    return set;
}

}  // namespace

TEST_CASE("gram02_builder: the last of keyword and prefix sets the head") {
    const LineShape a = ShapeBuilder{"x"}.keyword("A").prefix("B").emit(SwapEvent{});
    CHECK(a.name == "x");
    CHECK(a.head == HeadKind::Prefix);
    CHECK(a.headText == "B");
    const LineShape b = ShapeBuilder{"x"}.prefix("B").keyword("A").emit(SwapEvent{});
    CHECK(b.head == HeadKind::Keyword);
    CHECK(b.headText == "A");
    const LineShape none = ShapeBuilder{"x"}.slot("v", TokenKind::Int).emit(SwapEvent{});
    CHECK(none.head == HeadKind::None);
    CHECK(none.headText.empty());
}

TEST_CASE("gram02_builder: slots append in order and separators are stored") {
    const LineShape s = ShapeBuilder{"x"}
                            .slot("a", TokenKind::Int)
                            .slot("b", TokenKind::Coord)
                            .slot("c", TokenKind::Text)
                            .separators(",")
                            .emit(SwapEvent{});
    REQUIRE(s.slots.size() == 3U);
    CHECK(s.slots[0].name == "a");
    CHECK(s.slots[0].kind == TokenKind::Int);
    CHECK(s.slots[1].name == "b");
    CHECK(s.slots[1].kind == TokenKind::Coord);
    CHECK(s.slots[2].name == "c");
    CHECK(s.slots[2].kind == TokenKind::Text);
    CHECK(s.separators == ",");
    CHECK_FALSE(static_cast<bool>(s.custom));
}

TEST_CASE("gram02_builder: emit and map store the event mapping") {
    const LineShape e = ShapeBuilder{"x"}.keyword("A").emit(SwapEvent{});
    REQUIRE(static_cast<bool>(e.toEvent));
    CHECK(e.toEvent(ShapeMatch{}) == SearchEvent{SwapEvent{}});
    const LineShape m = ShapeBuilder{"x"}.keyword("A").map(
        [](const ShapeMatch&) { return SearchEvent{CustomEvent{"m", {}}}; });
    REQUIRE(static_cast<bool>(m.toEvent));
    CHECK(m.toEvent(ShapeMatch{}) == SearchEvent{CustomEvent{"m", {}}});
}

TEST_CASE("gram02_builder: customShape sets only the name and the matcher") {
    const LineShape c = grammar::customShape("c", noMatch);
    CHECK(c.name == "c");
    CHECK(c.head == HeadKind::None);
    CHECK(c.slots.empty());
    CHECK(c.separators.empty());
    CHECK(static_cast<bool>(c.custom));
    CHECK_FALSE(static_cast<bool>(c.toEvent));
}

TEST_CASE("gram02_check: rejections 1 to 4 (name, custom mix, no mapping, empty head)") {
    checkRejected(ShapeBuilder{""}.keyword("SWAP").emit(SwapEvent{}));

    LineShape withHead = grammar::customShape("c", noMatch);
    withHead.head      = HeadKind::Keyword;
    withHead.headText  = "X";
    checkRejected(withHead);
    LineShape withSlots = grammar::customShape("c", noMatch);
    withSlots.slots.push_back(grammar::Slot{"v", TokenKind::Int});
    checkRejected(withSlots);
    LineShape withSeparators  = grammar::customShape("c", noMatch);
    withSeparators.separators = ",";
    checkRejected(withSeparators);
    LineShape withMapper = grammar::customShape("c", noMatch);
    withMapper.toEvent   = [](const ShapeMatch&) { return SearchEvent{SwapEvent{}}; };
    checkRejected(withMapper);

    checkRejected(ShapeBuilder{"x"}.keyword("A").map({}));
    checkRejected(grammar::customShape("c", {}));

    checkRejected(ShapeBuilder{"x"}.keyword("").emit(SwapEvent{}));
    checkRejected(ShapeBuilder{"x"}.prefix("").emit(SwapEvent{}));
}

TEST_CASE("gram02_check: rejections 5 to 8 (keyword, no head or slot, slot names, Text)") {
    checkRejected(ShapeBuilder{"x"}.keyword("A B").emit(SwapEvent{}));
    checkRejected(ShapeBuilder{"x"}.keyword("A\t").emit(SwapEvent{}));
    checkRejected(ShapeBuilder{"x"}.keyword("a,b").separators(",").emit(SwapEvent{}));

    checkRejected(ShapeBuilder{"x"}.emit(SwapEvent{}));

    checkRejected(ShapeBuilder{"x"}.slot("", TokenKind::Int).emit(SwapEvent{}));
    checkRejected(
        ShapeBuilder{"x"}.slot("v", TokenKind::Int).slot("v", TokenKind::Coord).emit(SwapEvent{}));

    checkRejected(
        ShapeBuilder{"x"}.slot("t", TokenKind::Text).slot("v", TokenKind::Int).emit(SwapEvent{}));
}

TEST_CASE("gram02_check: valid shapes pass; the Fallback tier takes none") {
    CHECK(grammar::checkShape(swapShape()).has_value());
    CHECK(grammar::checkShape(pairShape()).has_value());
    CHECK(grammar::checkShape(grammar::customShape("c", noMatch)).has_value());

    ShapeSet set;
    CHECK_FALSE(set.add(Tier::Fallback, swapShape()).has_value());
    CHECK(set.size(Tier::Fallback) == 0U);
    CHECK(set.size(Tier::User) == 0U);
    CHECK(set.add(Tier::User, swapShape()).has_value());
    CHECK(set.size(Tier::User) == 1U);
    CHECK(set.size(Tier::Terminal) == 0U);
    CHECK(set.size(Tier::Builtin) == 0U);
    CHECK(set.size(Tier::Fallback) == 0U);
}

TEST_CASE("gram02_head: a keyword is the exact first word of the trimmed line") {
    CHECK(matches(swapShape(), "SWAP"));
    CHECK(matches(swapShape(), "  SWAP \r"));
    CHECK_FALSE(matches(swapShape(), "SWAPx"));
    CHECK_FALSE(matches(swapShape(), "swap"));
    CHECK_FALSE(matches(swapShape(), "SWAP now"));

    CHECK(parseWith(errorShape(), "ERROR") == SearchEvent{ErrorEvent{""}});
    CHECK(parseWith(errorShape(), "ERROR  bad   thing \r") ==
          SearchEvent{ErrorEvent{"bad   thing"}});
    CHECK_FALSE(matches(errorShape(), "ERRORx"));
}

TEST_CASE("gram02_head: a prefix needs no blank after it") {
    CHECK(parseWith(aboutShape(), R"(name="Rapfi", version="1")") ==
          SearchEvent{
              CustomEvent{"about", {{"rest", Value{std::string{R"("Rapfi", version="1")"}}}}}});
    CHECK_FALSE(matches(aboutShape(), R"(xname="a")"));

    const LineShape done = ShapeBuilder{"done"}.prefix("DONE").emit(CustomEvent{"done", {}});
    CHECK(matches(done, "DONE  "));
    CHECK_FALSE(matches(done, "DONEx"));
}

TEST_CASE("gram02_head: separators split slots and also end the keyword") {
    const SearchEvent pair34{
        CustomEvent{"pair", {{"a", Value{std::int64_t{3}}}, {"b", Value{std::int64_t{4}}}}}};
    CHECK(parseWith(pairShape(), "pair 3,4") == pair34);
    CHECK(parseWith(pairShape(), "pair 3, 4") == pair34);
    CHECK(parseWith(pairShape(), "pair,3,4") == pair34);
    CHECK_FALSE(matches(pairShape(), "pair 3"));
    CHECK_FALSE(matches(pairShape(), "pair 3,x"));
}

TEST_CASE("gram02_slots: a Coord slot reads one lexeme and the arity is exact") {
    const SearchEvent best{BestMoveEvent{Coord{7, 7}}};
    CHECK(parseWith(moveShape(), "7,7") == best);
    CHECK(parseWith(moveShape(), " 7,7 ") == best);
    CHECK_FALSE(matches(moveShape(), "7,7 x"));
    CHECK_FALSE(matches(moveShape(), "7,7,1"));
    CHECK_FALSE(matches(moveShape(), "x,7"));
}

TEST_CASE("gram02_slots: the slot kind resolves Count versus Int") {
    const auto big = grammar::matchShape(nodesShape(), "n 1.2M");
    REQUIRE(big.has_value());
    REQUIRE(big->slots.size() == 1U);
    CHECK(big->slots[0].name == "v");
    CHECK(big->slots[0].token == lex::Token{TokenKind::Count, std::int64_t{1200000}});

    const auto count = grammar::matchShape(nodesShape(), "n 15");
    REQUIRE(count.has_value());
    CHECK(count->slots[0].token == lex::Token{TokenKind::Count, std::int64_t{15}});

    const auto start = grammar::matchShape(startShape(), "START 15");
    REQUIRE(start.has_value());
    CHECK(start->slots[0].token == lex::Token{TokenKind::Int, std::int64_t{15}});

    CHECK_FALSE(matches(nodesShape(), "n"));
}

TEST_CASE("gram02_slots: find and get look a slot up by name") {
    const auto nodes = grammar::matchShape(nodesShape(), "n 15");
    REQUIRE(nodes.has_value());
    CHECK(nodes->line == "n 15");
    REQUIRE(nodes->find("v") != nullptr);
    CHECK(*nodes->find("v") == lex::Token{TokenKind::Count, std::int64_t{15}});
    CHECK(nodes->find("nope") == nullptr);

    const auto coord = grammar::matchShape(moveShape(), "7,7");
    REQUIRE(coord.has_value());
    REQUIRE(coord->get<Coord>("at") != nullptr);
    CHECK(*coord->get<Coord>("at") == Coord{7, 7});
    CHECK(coord->get<std::string>("at") == nullptr);
    CHECK(coord->get<Coord>("nope") == nullptr);
}

TEST_CASE("gram02_slots_lifetime: a match outlives the temporary shape it was matched with") {
    // Each shape is a temporary that dies with its matchShape statement; only tsan or ASan sees
    // a dangling slot name. Names longer than the inline buffer make the shape own heap memory.
    const std::string at   = "a-slot-name-longer-than-sso";
    const std::string rest = "a-record-name-longer-than-sso";

    const ShapeBuilder atBuilder = ShapeBuilder{"at"}.slot(at, TokenKind::Coord);
    const auto         coord     = grammar::matchShape(atBuilder.emit(SwapEvent{}), "7,7");
    REQUIRE(coord.has_value());
    CHECK(coord->slots[0].name == at);
    REQUIRE(coord->get<Coord>(at) != nullptr);
    CHECK(*coord->get<Coord>(at) == Coord{7, 7});

    const grammar::RecordSpec spec{.keys = {{"depth", TokenKind::Int}}};
    const ShapeBuilder        infoBuilder = ShapeBuilder{"info"}.keyword("info").record(rest, spec);
    const auto info = grammar::matchShape(infoBuilder.emit(SwapEvent{}), "info depth 12");
    REQUIRE(info.has_value());
    REQUIRE(info->find(rest) != nullptr);
    const grammar::Record* record = info->record(rest);
    REQUIRE(record != nullptr);
    REQUIRE(record->get<std::int64_t>("depth") != nullptr);
    CHECK(*record->get<std::int64_t>("depth") == 12);
}

TEST_CASE("gram02_tiers: Terminal, then User, then Builtin whatever the add order") {
    const ShapeSet set = tierSet(true);

    const grammar::ShapeResult moved = set.match("7,7");
    CHECK(moved.event == SearchEvent{BestMoveEvent{Coord{7, 7}}});
    CHECK(moved.tier == Tier::Terminal);
    CHECK(moved.index == 0U);

    const grammar::ShapeResult swapped = set.match("SWAP");
    CHECK(swapped.event == SearchEvent{SwapEvent{}});
    CHECK(swapped.tier == Tier::Terminal);
    CHECK(swapped.index == 1U);

    const grammar::ShapeResult failed = set.match("ERROR x");
    CHECK(failed.event == SearchEvent{ErrorEvent{"x"}});
    CHECK(failed.tier == Tier::Terminal);
    CHECK(failed.index == 2U);

    for (const std::string_view line : {"MESSAGE hi", "hello"}) {
        const grammar::ShapeResult user = set.match(line);
        CHECK(user.event == SearchEvent{CustomEvent{"user", {}}});
        CHECK(user.tier == Tier::User);
        CHECK(user.index == 0U);
    }
}

TEST_CASE("gram02_tiers: without the user shape, Builtin answers MESSAGE") {
    const grammar::ShapeResult r = tierSet(false).match("MESSAGE hi");
    CHECK(r.event == SearchEvent{MessageEvent{"hi"}});
    CHECK(r.tier == Tier::Builtin);
    CHECK(r.index == 0U);
}

TEST_CASE("gram02_tiers: a Builtin shape added before a matching User shape never wins") {
    ShapeSet set;
    REQUIRE(set.add(Tier::Builtin, messageShape()).has_value());
    REQUIRE(set.add(Tier::User, ShapeBuilder{"user"}
                                    .keyword("MESSAGE")
                                    .slot("text", TokenKind::Text)
                                    .emit(CustomEvent{"user", {}}))
                .has_value());
    const grammar::ShapeResult r = set.match("MESSAGE hi");
    CHECK(r.event == SearchEvent{CustomEvent{"user", {}}});
    CHECK(r.tier == Tier::User);
    CHECK(r.index == 0U);
}

TEST_CASE("gram02_tiers: a user shape cannot claim a terminal line") {
    SUBCASE("a user keyword SWAP") {
        ShapeSet set;
        REQUIRE(set.add(Tier::User, userKeyword("SWAP", "steal")).has_value());
        REQUIRE(set.add(Tier::Terminal, swapShape()).has_value());
        const grammar::ShapeResult r = set.match("SWAP");
        CHECK(r.event == SearchEvent{SwapEvent{}});
        CHECK(r.tier == Tier::Terminal);
    }
    SUBCASE("a user Coord slot") {
        ShapeSet set;
        REQUIRE(
            set.add(Tier::User,
                    ShapeBuilder{"user"}.slot("c", TokenKind::Coord).emit(CustomEvent{"steal", {}}))
                .has_value());
        REQUIRE(set.add(Tier::Terminal, moveShape()).has_value());
        const grammar::ShapeResult r = set.match("7,7");
        CHECK(r.event == SearchEvent{BestMoveEvent{Coord{7, 7}}});
        CHECK(r.tier == Tier::Terminal);
    }
    SUBCASE("a custom user shape matching every line") {
        ShapeSet set;
        REQUIRE(set.add(Tier::User, grammar::customShape("steal",
                                                         [](std::string_view) {
                                                             return std::optional<SearchEvent>{
                                                                 CustomEvent{"steal", {}}};
                                                         }))
                    .has_value());
        REQUIRE(set.add(Tier::Terminal, swapShape()).has_value());
        const grammar::ShapeResult r = set.match("SWAP");
        CHECK(r.event == SearchEvent{SwapEvent{}});
        CHECK(r.tier == Tier::Terminal);
        CHECK(set.parse("other") == SearchEvent{CustomEvent{"steal", {}}});
    }
}

TEST_CASE("gram02_order: when two shapes of a tier match, the first added wins") {
    const LineShape a = ShapeBuilder{"a"}
                            .keyword("MESSAGE")
                            .slot("text", TokenKind::Text)
                            .emit(CustomEvent{"a", {}});
    const LineShape b = ShapeBuilder{"b"}
                            .keyword("MESSAGE")
                            .slot("text", TokenKind::Text)
                            .emit(CustomEvent{"b", {}});

    ShapeSet ab;
    REQUIRE(ab.add(Tier::User, a).has_value());
    REQUIRE(ab.add(Tier::User, b).has_value());
    const grammar::ShapeResult first = ab.match("MESSAGE hi");
    CHECK(first.event == SearchEvent{CustomEvent{"a", {}}});
    CHECK(first.index == 0U);

    ShapeSet ba;
    REQUIRE(ba.add(Tier::User, b).has_value());
    REQUIRE(ba.add(Tier::User, a).has_value());
    const grammar::ShapeResult second = ba.match("MESSAGE hi");
    CHECK(second.event == SearchEvent{CustomEvent{"b", {}}});
    CHECK(second.index == 0U);
}

TEST_CASE("gram02_order: a shape whose slot fails gives way to the next one") {
    ShapeSet set;
    REQUIRE(
        set.add(Tier::User,
                ShapeBuilder{"a"}.keyword("n").slot("v", TokenKind::Int).emit(CustomEvent{"a", {}}))
            .has_value());
    REQUIRE(
        set.add(
               Tier::User,
               ShapeBuilder{"b"}.keyword("n").slot("v", TokenKind::Text).emit(CustomEvent{"b", {}}))
            .has_value());

    const grammar::ShapeResult text = set.match("n 1.2M");
    CHECK(text.event == SearchEvent{CustomEvent{"b", {}}});
    CHECK(text.tier == Tier::User);
    CHECK(text.index == 1U);

    const grammar::ShapeResult integer = set.match("n 12");
    CHECK(integer.event == SearchEvent{CustomEvent{"a", {}}});
    CHECK(integer.index == 0U);
}

TEST_CASE("gram02_custom: a custom shape gets the raw line; empty falls through") {
    std::string received;
    ShapeSet    set;
    REQUIRE(set.add(Tier::User, grammar::customShape("odd",
                                                     [&received](std::string_view line) {
                                                         received = std::string{line};
                                                         if (trimmed(line) != "odd") {
                                                             return std::optional<SearchEvent>{};
                                                         }
                                                         return std::optional<SearchEvent>{
                                                             CustomEvent{"odd", {}}};
                                                     }))
                .has_value());

    const grammar::ShapeResult odd = set.match("  odd\r");
    CHECK(odd.event == SearchEvent{CustomEvent{"odd", {}}});
    CHECK(odd.tier == Tier::User);
    CHECK(received == "  odd\r");

    const grammar::ShapeResult even = set.match("even");
    CHECK(even.event == SearchEvent{UnparsedEvent{"even"}});
    CHECK(even.tier == Tier::Fallback);
    CHECK(received == "even");
}

TEST_CASE("gram02_custom: matchShape never matches a custom shape") {
    const LineShape always = grammar::customShape(
        "odd", [](std::string_view) { return std::optional<SearchEvent>{CustomEvent{"odd", {}}}; });
    CHECK_FALSE(grammar::matchShape(always, "odd").has_value());
}

TEST_CASE("gram02_fallback: an empty set keeps the raw line as UnparsedEvent") {
    const ShapeSet             set;
    const grammar::ShapeResult r = set.match("anything  ");
    CHECK(r.event == SearchEvent{UnparsedEvent{"anything  "}});
    CHECK(r.tier == Tier::Fallback);
    CHECK(r.index == 0U);
    CHECK(set.parse("") == SearchEvent{UnparsedEvent{""}});
    CHECK(set.match("").tier == Tier::Fallback);
}
