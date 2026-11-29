// EP-04: profile shapes compiled into Tier::User line shapes (include/gomo/profile/shapes.hpp).
#include "gomo/profile/shapes.hpp"

#include <doctest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "gomo/profile/loader.hpp"

using namespace gomo;
using namespace gomo::profile;

namespace {

ShapeDef customDef(std::string name, std::string pattern, std::vector<Field> fields) {
    ShapeDef def{
        .name = std::move(name), .pattern = std::move(pattern), .fields = std::move(fields)};
    def.map = EventMap{Target::Custom, def.name, {}};
    return def;
}

grammar::ShapeSet userSet(const Profile& profile) {
    auto shapes = userShapes(profile);
    REQUIRE(shapes.has_value());
    grammar::ShapeSet set;
    for (auto& shape : *shapes) REQUIRE(set.add(grammar::Tier::User, std::move(shape)).has_value());
    return set;
}

}  // namespace

TEST_CASE("ep04_shapes one user shape per profile shape, in profile order") {
    Profile profile;
    profile.shapes.push_back(customDef("first", "^A (\\d+)$", {{"n", ArgType::Int}}));
    profile.shapes.push_back(customDef("second", "^A", {}));
    auto shapes = userShapes(profile);
    REQUIRE(shapes.has_value());
    REQUIRE(shapes->size() == 2);
    CHECK((*shapes)[0].name == "first");
    CHECK((*shapes)[1].name == "second");

    const auto set = userSet(profile);
    auto       hit = set.match("A 12");
    CHECK(hit.tier == grammar::Tier::User);
    CHECK(hit.index == 0);
    CHECK(hit.event == SearchEvent{CustomEvent{"first", {{"n", Value{std::int64_t{12}}}}}});
    // `A x` fails the int type of the first shape, so the second one takes the line.
    CHECK(set.parse("A x") == SearchEvent{CustomEvent{"second", {}}});
    CHECK(set.match("B").tier == grammar::Tier::Fallback);
}

TEST_CASE("ep04_shapes fields are typed by capture group") {
    Profile profile;
    profile.shapes.push_back(customDef("all", "^(\\S+) (\\S+) (\\S+) (\\S+) (\\S+)$",
                                       {{"i", ArgType::Int},
                                        {"d", ArgType::Double},
                                        {"b", ArgType::Bool},
                                        {"c", ArgType::Coord},
                                        {"s", ArgType::String}}));
    const auto set = userSet(profile);
    CHECK(set.parse("-3 0.5 yes 7,8 word") ==
          SearchEvent{CustomEvent{"all",
                                  {{"i", Value{std::int64_t{-3}}},
                                   {"d", Value{0.5}},
                                   {"b", Value{true}},
                                   {"c", Value{Coord{7, 8}}},
                                   {"s", Value{std::string{"word"}}}}}});
    CHECK(set.parse("1 2 off 0,0 w") == SearchEvent{CustomEvent{"all",
                                                                {{"i", Value{std::int64_t{1}}},
                                                                 {"d", Value{2.0}},
                                                                 {"b", Value{false}},
                                                                 {"c", Value{Coord{0, 0}}},
                                                                 {"s", Value{std::string{"w"}}}}}});
    // A field that does not fit its type is no match.
    CHECK(set.match("1 2 maybe 0,0 w").tier == grammar::Tier::Fallback);
    CHECK(set.match("1 2 on 2000,0 w").tier == grammar::Tier::Fallback);
}

TEST_CASE("ep04_shapes an optional group that took no part is empty text") {
    Profile profile;
    profile.shapes.push_back(customDef("opt", "^X(?: (\\w+))?$", {{"word", ArgType::String}}));
    profile.shapes.push_back(customDef("num", "^Y(?: (\\d+))?$", {{"n", ArgType::Int}}));
    const auto set = userSet(profile);
    CHECK(set.parse("X") == SearchEvent{CustomEvent{"opt", {{"word", Value{std::string{}}}}}});
    CHECK(set.parse("X hi") ==
          SearchEvent{CustomEvent{"opt", {{"word", Value{std::string{"hi"}}}}}});
    // Empty text is no int, so an unmatched int group is no match.
    CHECK(set.match("Y").tier == grammar::Tier::Fallback);
}

TEST_CASE("ep04_shapes an unmatched optional group is left out of an Info or Message map") {
    Profile  profile;
    ShapeDef info{.name    = "depth",
                  .pattern = "^DEPTH (\\d+)(?: NODES (\\d+))?$",
                  .fields  = {{"d", ArgType::Int}, {"n", ArgType::Int}},
                  .map     = EventMap{Target::Info, {}, {{"d", "depth"}, {"n", "nodes"}}}};
    ShapeDef message{.name    = "say",
                     .pattern = "^SAY(?: (\\d+))?$",
                     .fields  = {{"t", ArgType::Int}},
                     .map     = EventMap{Target::Message, {}, {{"t", "text"}}}};
    profile.shapes = {info, message};
    const auto set = userSet(profile);
    CHECK(set.parse("DEPTH 9") == SearchEvent{InfoEvent{.depth = 9}});
    CHECK(set.parse("DEPTH 9 NODES 5") ==
          SearchEvent{InfoEvent{.depth = 9, .nodes = std::int64_t{5}}});
    CHECK(set.parse("SAY") == SearchEvent{MessageEvent{}});
    CHECK(set.parse("SAY 12") == SearchEvent{MessageEvent{"12"}});
    // A group that took part still has to fit its type.
    CHECK(set.match("DEPTH x").tier == grammar::Tier::Fallback);
}

TEST_CASE("ep04_shapes a match goes through the shape's event map") {
    Profile  profile;
    ShapeDef info{.name    = "depth",
                  .pattern = "^DEPTH (\\d+) NODES (\\d+)$",
                  .fields  = {{"d", ArgType::Int}, {"n", ArgType::Int}},
                  .map     = EventMap{Target::Info, {}, {{"d", "depth"}, {"n", "nodes"}}}};
    ShapeDef message{.name    = "say",
                     .pattern = "^SAY (.*)$",
                     .fields  = {{"t", ArgType::String}},
                     .map     = EventMap{Target::Message, {}, {{"t", "text"}}}};
    ShapeDef renamed{
        .name    = "cell",
        .pattern = "^CELL (\\S+) (\\S+)$",
        .fields  = {{"at", ArgType::Coord}, {"what", ArgType::String}},
        .map     = EventMap{Target::Custom, "gomo.cell", {{"at", "coord"}, {"what", "label"}}}};
    profile.shapes = {info, message, renamed};
    const auto set = userSet(profile);
    CHECK(set.parse("DEPTH 9 NODES 1234") ==
          SearchEvent{InfoEvent{.depth = 9, .nodes = std::int64_t{1234}}});
    CHECK(set.parse("SAY hello there") == SearchEvent{MessageEvent{"hello there"}});
    CHECK(set.parse("CELL 3,4 vcf") ==
          SearchEvent{CustomEvent{
              "gomo.cell", {{"coord", Value{Coord{3, 4}}}, {"label", Value{std::string{"vcf"}}}}}});
}

TEST_CASE("ep04_shapes a bad shape is an error naming it, never an exception") {
    Profile badRegex;
    badRegex.shapes.push_back(customDef("ok", "^OK$", {}));
    badRegex.shapes.push_back(customDef("broken", "^(oops$", {}));
    auto result = userShapes(badRegex);
    REQUIRE(!result.has_value());
    CHECK(result.error().starts_with("broken: bad regex: "));

    Profile groups;
    groups.shapes.push_back(customDef("count", "^(a)(b)$", {{"x", ArgType::String}}));
    result = userShapes(groups);
    REQUIRE(!result.has_value());
    CHECK(result.error() == "count: regex has 2 capture groups but 1 fields");

    Profile invalid;
    invalid.shapes.push_back(
        customDef("twice", "^(a)(b)$", {{"x", ArgType::String}, {"x", ArgType::String}}));
    result = userShapes(invalid);
    REQUIRE(!result.has_value());
    CHECK(result.error() == checkShapeDef(invalid.shapes[0]).error());

    CHECK(userShapes(Profile{}).value().empty());
}

TEST_CASE("ep04_shapes a loaded profile compiles as gomo-cli's parse rules read") {
    Profile    profile;
    const auto loaded =
        load("x.ext", "parse vct regex=\"^VCT (\\d+) (\\S+)$\" fields=len:int,at:coord\n", profile);
    REQUIRE(loaded.errors.empty());
    const auto set = userSet(profile);
    CHECK(set.parse("VCT 5 7,7") ==
          SearchEvent{
              CustomEvent{"vct", {{"len", Value{std::int64_t{5}}}, {"at", Value{Coord{7, 7}}}}}});
}

TEST_CASE("ep04_shapes copies of one compiled set match on two threads") {
    Profile profile;
    profile.shapes.push_back(customDef("n", "^N (\\d+)$", {{"v", ArgType::Int}}));
    const auto set  = std::make_shared<const grammar::ShapeSet>(userSet(profile));
    const auto copy = *set;
    auto       run  = [](const grammar::ShapeSet& s, int base, int& wrong) {
        for (int i = 0; i < 2000; ++i) {
            const auto value = std::int64_t{base + i};
            const auto event = s.parse("N " + std::to_string(value));
            if (event != SearchEvent{CustomEvent{"n", {{"v", Value{value}}}}}) ++wrong;
        }
    };
    int         wrongA = 0;
    int         wrongB = 0;
    std::thread a([&] { run(*set, 0, wrongA); });
    std::thread b([&] { run(copy, 100000, wrongB); });
    a.join();
    b.join();
    CHECK(wrongA == 0);
    CHECK(wrongB == 0);
}
