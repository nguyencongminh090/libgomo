#include "gomo/profile/profile.hpp"

#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace gomo;
using namespace gomo::profile;

namespace {

using Fields = std::vector<std::pair<std::string, Value>>;

CommandDef vcn() {
    CommandDef def;
    def.name          = "vcn";
    def.head          = "YXVCN";
    def.args          = {ArgType::Int, ArgType::Coords};
    def.setupPosition = true;
    def.terminator    = "DONE";
    def.until         = Until{.terminal = true, .tokens = {"VCN"}};
    def.doc           = "Searches a VCN.";
    def.source        = Source{"rapfi.ext", 3};
    return def;
}

ShapeDef shape(std::vector<Field> fields, EventMap map) {
    return ShapeDef{"rule", "(.*)", std::move(fields), std::move(map), Source{"x.ext", 1}};
}

bool fails(const ShapeDef& s) { return !checkShapeDef(s).has_value(); }

}  // namespace

TEST_CASE("ep02_model plain data copies and compares") {
    Profile a;
    a.protocol = "gomocup";
    a.commands.push_back(vcn());
    a.shapes.push_back(shape({{"n", ArgType::Int}}, EventMap{Target::Custom, "nodes", {}}));
    Profile b = a;
    CHECK(b.commands == a.commands);
    CHECK(b.shapes == a.shapes);
    b.commands.front().doc = "other";
    CHECK(b.commands != a.commands);
}

TEST_CASE("ep02_model find and commandNames keep load order") {
    Profile    p;
    CommandDef second = vcn();
    second.name       = "about2";
    p.commands        = {vcn(), second};
    p.shapes.push_back(shape({}, EventMap{Target::Custom, "t", {}}));
    CHECK(p.commandNames() == std::vector<std::string>{"vcn", "about2"});
    REQUIRE(p.find("about2") != nullptr);
    CHECK(p.find("about2")->head == "YXVCN");
    CHECK(p.find("missing") == nullptr);
    CHECK(p.findShape("rule") != nullptr);
    CHECK(p.findShape("nope") == nullptr);
}

TEST_CASE("ep02_model checkCommandDef accepts a full definition") {
    CHECK(checkCommandDef(vcn()).has_value());
    CommandDef bare;
    bare.name = "ping";
    bare.head = "PING";
    CHECK(checkCommandDef(bare).has_value());
}

TEST_CASE("ep02_model checkCommandDef rejects broken definitions") {
    CommandDef d = vcn();
    d.name       = "";
    CHECK_FALSE(checkCommandDef(d).has_value());
    d      = vcn();
    d.head = "";
    CHECK_FALSE(checkCommandDef(d).has_value());
    d      = vcn();
    d.head = "YX\nVCN";
    CHECK_FALSE(checkCommandDef(d).has_value());
    d            = vcn();
    d.terminator = "DO\rNE";
    CHECK_FALSE(checkCommandDef(d).has_value());
    d      = vcn();
    d.args = {ArgType::Coords, ArgType::Int};
    CHECK_FALSE(checkCommandDef(d).has_value());
    d           = vcn();
    d.until     = Until{};
    auto result = checkCommandDef(d);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == "vcn: empty until");
}

TEST_CASE("ep02_map custom with an empty table keeps every field in line order") {
    const Fields      in{{"x", std::int64_t{1}}, {"name", std::string{"a"}}};
    const SearchEvent event = toEvent(EventMap{Target::Custom, "pair", {}}, in);
    CHECK(event == SearchEvent{CustomEvent{"pair", in}});
}

TEST_CASE("ep02_map custom with a table renames in table order and drops the rest") {
    const Fields   in{{"a", std::int64_t{1}}, {"b", std::int64_t{2}}, {"c", std::int64_t{3}}};
    const EventMap map{Target::Custom, "t", {{"c", "z"}, {"a", "y"}}};
    const Fields   out{{"z", std::int64_t{3}}, {"y", std::int64_t{1}}};
    CHECK(toEvent(map, in) == SearchEvent{CustomEvent{"t", out}});
}

TEST_CASE("ep02_map info fills depth nodes score elapsed pv") {
    const Fields   in{{"d", std::int64_t{12}},
                      {"n", std::int64_t{5000000000}},
                      {"s", std::int64_t{-35}},
                      {"t", std::int64_t{250}},
                      {"line", std::vector<Coord>{{7, 7}, {8, 8}}},
                      {"ignored", std::string{"x"}}};
    const EventMap map{
        Target::Info,
        "",
        {{"d", "depth"}, {"n", "nodes"}, {"s", "score"}, {"t", "elapsed"}, {"line", "pv"}}};
    InfoEvent expected;
    expected.depth              = 12;
    expected.nodes              = 5000000000;
    expected.score              = Score{Score::Kind::Eval, -35};
    expected.elapsed            = std::chrono::milliseconds{250};
    expected.principalVariation = {{7, 7}, {8, 8}};
    CHECK(toEvent(map, in) == SearchEvent{expected});
}

TEST_CASE("ep02_map info mate sign picks MateIn or MatedIn") {
    const EventMap map{Target::Info, "", {{"m", "mate"}}};
    auto           score = [&](std::int64_t m) {
        return std::get<InfoEvent>(toEvent(map, Fields{{"m", m}})).score;
    };
    CHECK(score(3) == Score{Score::Kind::MateIn, 3});
    CHECK(score(-4) == Score{Score::Kind::MatedIn, 4});
    CHECK(score(0) == Score{Score::Kind::MateIn, 0});
}

TEST_CASE("ep02_map info builds one candidate from candidate fields") {
    const Fields   in{{"r", std::int64_t{2}}, {"mv", Coord{3, 4}}, {"v", std::int64_t{900}},
                      {"w", 0.625},           {"dr", 0.125},       {"s", std::int64_t{40}},
                      {"pv", Coord{3, 4}}};
    const EventMap map{Target::Info,
                       "",
                       {{"r", "candidate.rank"},
                        {"mv", "candidate.move"},
                        {"v", "candidate.visits"},
                        {"w", "candidate.winrate"},
                        {"dr", "candidate.drawrate"},
                        {"s", "candidate.score"},
                        {"pv", "candidate.pv"}}};
    Candidate      c;
    c.rank               = 2;
    c.move               = Coord{3, 4};
    c.visits             = 900;
    c.winrate            = 0.625;
    c.drawrate           = 0.125;
    c.score              = Score{Score::Kind::Eval, 40};
    c.principalVariation = {{3, 4}};
    InfoEvent expected;
    expected.candidates = {c};
    CHECK(toEvent(map, in) == SearchEvent{expected});
    // No candidate field present: no candidate.
    CHECK(std::get<InfoEvent>(toEvent(map, Fields{})).candidates.empty());
}

TEST_CASE("ep02_map message takes one field as text") {
    const EventMap map{Target::Message, "", {{"n", "text"}}};
    CHECK(toEvent(map, Fields{{"n", std::int64_t{42}}}) == SearchEvent{MessageEvent{"42"}});
    CHECK(toEvent(map, Fields{{"n", std::string{"hi there"}}}) ==
          SearchEvent{MessageEvent{"hi there"}});
}

TEST_CASE("ep02_map a missing or mistyped field is skipped") {
    const EventMap map{Target::Info, "", {{"d", "depth"}, {"n", "nodes"}}};
    InfoEvent      expected;
    expected.nodes = 7;
    CHECK(toEvent(map, Fields{{"n", std::int64_t{7}}}) == SearchEvent{expected});
    CHECK(toEvent(map, Fields{{"d", std::string{"x"}}, {"n", std::int64_t{7}}}) ==
          SearchEvent{expected});
}

TEST_CASE("ep02_map checkShapeDef accepts well typed maps") {
    CHECK(checkShapeDef(shape({{"d", ArgType::Int}, {"pv", ArgType::Coords}},
                              EventMap{Target::Info, "", {{"d", "depth"}, {"pv", "pv"}}}))
              .has_value());
    CHECK(checkShapeDef(shape({{"pv", ArgType::Coord}}, EventMap{Target::Info, "", {{"pv", "pv"}}}))
              .has_value());
    CHECK(
        checkShapeDef(shape({{"m", ArgType::Bool}}, EventMap{Target::Message, "", {{"m", "text"}}}))
            .has_value());
    CHECK(checkShapeDef(shape({{"a", ArgType::Double}}, EventMap{Target::Custom, "mine", {}}))
              .has_value());
}

TEST_CASE("ep02_map checkShapeDef rejects maps that could not always apply") {
    // A field type that cannot fill its target.
    CHECK(fails(shape({{"d", ArgType::String}}, EventMap{Target::Info, "", {{"d", "depth"}}})));
    CHECK(fails(
        shape({{"w", ArgType::Int}}, EventMap{Target::Info, "", {{"w", "candidate.winrate"}}})));
    // An unknown target name.
    CHECK(fails(shape({{"d", ArgType::Int}}, EventMap{Target::Info, "", {{"d", "speed"}}})));
    // A table naming a field the shape lacks.
    CHECK(fails(shape({{"d", ArgType::Int}}, EventMap{Target::Info, "", {{"x", "depth"}}})));
    // Duplicate names: a field declared twice, a target filled twice.
    CHECK(fails(
        shape({{"d", ArgType::Int}, {"d", ArgType::Int}}, EventMap{Target::Custom, "t", {}})));
    CHECK(fails(shape({{"a", ArgType::Int}, {"b", ArgType::Int}},
                      EventMap{Target::Custom, "t", {{"a", "x"}, {"b", "x"}}})));
    CHECK(fails(shape({{"a", ArgType::Int}, {"b", ArgType::Int}},
                      EventMap{Target::Info, "", {{"a", "score"}, {"b", "mate"}}})));
    // Tags: custom needs one, info and message take none.
    CHECK(fails(shape({}, EventMap{Target::Custom, "", {}})));
    CHECK(fails(shape({{"d", ArgType::Int}}, EventMap{Target::Info, "t", {{"d", "depth"}}})));
    // Message: exactly one field to text.
    CHECK(fails(shape({{"m", ArgType::String}}, EventMap{Target::Message, "", {}})));
    CHECK(fails(shape({{"m", ArgType::String}}, EventMap{Target::Message, "", {{"m", "body"}}})));
    // Name and pattern are required.
    ShapeDef noName = shape({}, EventMap{Target::Custom, "t", {}});
    noName.name     = "";
    CHECK(fails(noName));
    ShapeDef noPattern = shape({}, EventMap{Target::Custom, "t", {}});
    noPattern.pattern  = "";
    CHECK(fails(noPattern));
}

TEST_CASE("ep02_tags standard fields are documented") {
    auto cell = standardFields(tags::cell);
    REQUIRE(cell.size() == 3);
    CHECK(cell[0].name == "coord");
    CHECK(cell[0].type == ArgType::Coord);
    CHECK(cell[0].required);
    CHECK(cell[1].name == "label");
    CHECK_FALSE(cell[1].required);
    CHECK(cell[2].name == "value");
    CHECK_FALSE(cell[2].type.has_value());

    auto status = standardFields(tags::status);
    REQUIRE(status.size() == 2);
    CHECK(status[0].name == "key");
    CHECK(status[0].required);
    CHECK(status[1].name == "value");
    CHECK(status[1].required);

    auto progress = standardFields(tags::progress);
    REQUIRE(progress.size() == 3);
    CHECK(progress[0].name == "done");
    CHECK(progress[0].type == ArgType::Int);
    CHECK(progress[0].required);
    CHECK(progress[1].name == "total");
    CHECK(progress[2].name == "text");

    CHECK(standardFields("mine").empty());
    CHECK(standardFields("gomo.other").empty());
}

TEST_CASE("ep02_tags checkShapeDef accepts shapes that fill a standard tag") {
    CHECK(checkShapeDef(shape({{"coord", ArgType::Coord}, {"value", ArgType::Double}},
                              EventMap{Target::Custom, "gomo.cell", {}}))
              .has_value());
    CHECK(checkShapeDef(
              shape({{"c", ArgType::Coord}, {"l", ArgType::String}},
                    EventMap{Target::Custom, "gomo.cell", {{"c", "coord"}, {"l", "label"}}}))
              .has_value());
    CHECK(checkShapeDef(shape({{"key", ArgType::String}, {"value", ArgType::Int}},
                              EventMap{Target::Custom, "gomo.status", {}}))
              .has_value());
    CHECK(checkShapeDef(shape({{"done", ArgType::Int}, {"total", ArgType::Int}},
                              EventMap{Target::Custom, "gomo.progress", {}}))
              .has_value());
}

TEST_CASE("ep02_tags checkShapeDef rejects a broken standard tag") {
    // Missing required field.
    CHECK(fails(shape({{"label", ArgType::String}}, EventMap{Target::Custom, "gomo.cell", {}})));
    CHECK(fails(shape({{"key", ArgType::String}}, EventMap{Target::Custom, "gomo.status", {}})));
    // Wrong type.
    CHECK(fails(shape({{"coord", ArgType::String}}, EventMap{Target::Custom, "gomo.cell", {}})));
    CHECK(fails(shape({{"done", ArgType::Double}}, EventMap{Target::Custom, "gomo.progress", {}})));
    // Unknown field.
    CHECK(fails(shape({{"done", ArgType::Int}, {"eta", ArgType::Int}},
                      EventMap{Target::Custom, "gomo.progress", {}})));
    // Any other gomo.* tag is reserved.
    CHECK(fails(shape({{"x", ArgType::Int}}, EventMap{Target::Custom, "gomo.other", {}})));
}
