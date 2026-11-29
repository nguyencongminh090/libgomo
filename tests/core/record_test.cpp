#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gomo/core/line_shape.hpp"
#include "gomo/core/record.hpp"

using namespace gomo;
using grammar::LineShape;
using grammar::PairForm;
using grammar::RecordField;
using grammar::RecordSpec;
using grammar::ShapeBuilder;
using grammar::ShapeMatch;
using grammar::ShapeSet;
using grammar::Tier;
using lex::TokenKind;

namespace {

using namespace std::chrono_literals;

const RecordSpec uci{PairForm::Blank,
                     "",
                     {{"depth", TokenKind::Range},
                      {"multipv", TokenKind::Natural},
                      {"ev", TokenKind::Score},
                      {"n", TokenKind::Count},
                      {"v", TokenKind::Count},
                      {"w", TokenKind::PercentRate},
                      {"d", TokenKind::PercentRate},
                      {"tm", TokenKind::Natural},
                      {"pv", TokenKind::Text}},
                     false,
                     true};
const RecordSpec bar{PairForm::Blank,
                     "|",
                     {{"Speed", TokenKind::Count},
                      {"Depth", TokenKind::Range},
                      {"Eval", TokenKind::Score},
                      {"Node", TokenKind::Count},
                      {"Visit", TokenKind::Count},
                      {"Time", TokenKind::Duration},
                      {"V", TokenKind::Count},
                      {"SD", TokenKind::Natural}}};
const RecordSpec about{PairForm::Equals, ",", {{"name", TokenKind::Text}}, true, true};
const RecordSpec kv{PairForm::Equals,
                    "",
                    {{"a", TokenKind::Int}, {"b", TokenKind::Text}, {"c", TokenKind::Double}}};

RecordField typed(std::string_view key, std::string_view text, TokenKind kind,
                  lex::TokenValue value) {
    return {key, text, lex::Token{kind, std::move(value)}};
}

RecordField textField(std::string_view key, std::string_view text) {
    return typed(key, text, TokenKind::Text, std::string{text});
}

RecordField eval(std::string_view key, std::string_view text, int value) {
    return typed(key, text, TokenKind::Score, Score{Score::Kind::Eval, value});
}

void checkFields(const RecordSpec& spec, std::string_view text,
                 const std::vector<RecordField>& expected) {
    CAPTURE(text);
    const auto record = grammar::readRecord(spec, text);
    REQUIRE(record.has_value());
    CHECK(record->fields == expected);
}

void checkViews(const grammar::Record& record, const std::string& line) {
    for (const RecordField& field : record.fields) {
        CHECK(field.text.data() >= line.data());
        CHECK(field.text.data() < line.data() + line.size());
    }
}

LineShape infoShape() {
    return ShapeBuilder{"info"}.keyword("MESSAGE").record("r", uci).emit(CustomEvent{"info"});
}

}  // namespace

TEST_CASE("gram03_blank: typed fields, unknown pairs and text taking the rest") {
    constexpr std::string_view line = "depth 10-14 ev -34 n 1.25M n/ms 800 tm 900 pv 7,7 8,8 H9";
    std::vector<RecordField>   fields{
        typed("depth", "10-14", TokenKind::Range, lex::Range{10, 14}), eval("ev", "-34", -34),
        typed("n", "1.25M", TokenKind::Count, std::int64_t{1250000}),
        typed("tm", "900", TokenKind::Natural, std::int64_t{900}), textField("pv", "7,7 8,8 H9")};
    checkFields(uci, line, fields);

    RecordSpec uciAll  = uci;
    uciAll.keepUnknown = true;
    fields.insert(fields.begin() + 3, RecordField{"n/ms", "800", std::nullopt});
    checkFields(uciAll, line, fields);

    checkFields(uci, "  pv   7,7   8,8  ", {textField("pv", "7,7   8,8")});
    checkFields(
        uci, "depth 5 ev 12",
        {typed("depth", "5", TokenKind::Range, lex::Range{5, std::nullopt}), eval("ev", "12", 12)});
    checkFields(uci, "depth 5 ev",
                {typed("depth", "5", TokenKind::Range, lex::Range{5, std::nullopt})});
    checkFields(uci, "depth", {});
}

TEST_CASE("gram03_blank: percentages, search metrics and rejected values") {
    const auto metrics = grammar::readRecord(
        uci, "multipv 1 ev 42 w 61.25 d 12.50 stdev 0.15 v 1.5K seldepth 14 n 2.4M tm 500 "
             "prior 0.30 pv H8 G8");
    REQUIRE(metrics.has_value());
    REQUIRE(metrics->fields.size() == 8U);
    CHECK(metrics->fields[0] == typed("multipv", "1", TokenKind::Natural, std::int64_t{1}));
    CHECK(metrics->fields[1] == eval("ev", "42", 42));
    CHECK(metrics->fields[2].key == "w");
    CHECK(metrics->fields[2].text == "61.25");
    CHECK(metrics->fields[3].key == "d");
    CHECK(metrics->fields[3].text == "12.50");
    REQUIRE(metrics->get<double>("w") != nullptr);
    REQUIRE(metrics->get<double>("d") != nullptr);
    CHECK(*metrics->get<double>("w") == doctest::Approx(0.6125));
    CHECK(*metrics->get<double>("d") == doctest::Approx(0.125));
    CHECK(metrics->fields[4] == typed("v", "1.5K", TokenKind::Count, std::int64_t{1500}));
    CHECK(metrics->fields[5] == typed("n", "2.4M", TokenKind::Count, std::int64_t{2400000}));
    CHECK(metrics->fields[6] == typed("tm", "500", TokenKind::Natural, std::int64_t{500}));
    CHECK(metrics->fields[7] == textField("pv", "H8 G8"));

    const auto bad = grammar::readRecord(uci, "multipv x ev 7 pv 1,1");
    REQUIRE(bad.has_value());
    REQUIRE(bad->fields.size() == 3U);
    CHECK(bad->fields[0] == RecordField{"multipv", "x", std::nullopt});
    CHECK(bad->fields[1] == eval("ev", "7", 7));
    CHECK(bad->fields[2] == textField("pv", "1,1"));
    CHECK(bad->find("multipv") != nullptr);
    CHECK(bad->get<std::int64_t>("multipv") == nullptr);
    checkFields(uci, "depth x ev y", {{"depth", "x", std::nullopt}, {"ev", "y", std::nullopt}});
    checkFields(uci, "multipv 1 ev 0 w 105.00 d -1.00 pv H8",
                {typed("multipv", "1", TokenKind::Natural, std::int64_t{1}),
                 eval("ev", "0", 0),
                 {"w", "105.00", std::nullopt},
                 {"d", "-1.00", std::nullopt},
                 textField("pv", "H8")});
}

TEST_CASE("gram03_blank: repeated keys and leading key requirements") {
    const auto repeat = grammar::readRecord(uci, "n 1 depth 3 n 2");
    REQUIRE(repeat.has_value());
    CHECK(repeat->fields == std::vector<RecordField>{
                                typed("n", "1", TokenKind::Count, std::int64_t{1}),
                                typed("depth", "3", TokenKind::Range, lex::Range{3, std::nullopt}),
                                typed("n", "2", TokenKind::Count, std::int64_t{2})});
    REQUIRE(repeat->get<std::int64_t>("n") != nullptr);
    CHECK(*repeat->get<std::int64_t>("n") == 2);

    for (const std::string_view line : {"Load config from x", "hello depth 5", "", "  "}) {
        CAPTURE(line);
        CHECK_FALSE(grammar::readRecord(uci, line).has_value());
    }
    RecordSpec uciAll  = uci;
    uciAll.keepUnknown = true;
    uciAll.leadingKey  = false;
    checkFields(uciAll, "", {});
    checkFields(uciAll, "\t\r\n ", {});
}

TEST_CASE("gram03_bar: ranges, scores, counts and durations") {
    checkFields(bar, "Speed 333K | Depth 5-6 | Eval -170 | Node 373 | Time 1ms",
                {typed("Speed", "333K", TokenKind::Count, std::int64_t{333000}),
                 typed("Depth", "5-6", TokenKind::Range, lex::Range{5, 6}),
                 eval("Eval", "-170", -170),
                 typed("Node", "373", TokenKind::Count, std::int64_t{373}),
                 typed("Time", "1ms", TokenKind::Duration, 1ms)});
    checkFields(bar, "Speed 2M | Depth 20-31 | Eval +M5 | Node 12M | Time 3min",
                {typed("Speed", "2M", TokenKind::Count, std::int64_t{2000000}),
                 typed("Depth", "20-31", TokenKind::Range, lex::Range{20, 31}),
                 typed("Eval", "+M5", TokenKind::Score, Score{Score::Kind::MateIn, 5}),
                 typed("Node", "12M", TokenKind::Count, std::int64_t{12000000}),
                 typed("Time", "3min", TokenKind::Duration, 180000ms)});
    checkFields(bar, "Speed 12K | Visit 100 | Time 3ms",
                {typed("Speed", "12K", TokenKind::Count, std::int64_t{12000}),
                 typed("Visit", "100", TokenKind::Count, std::int64_t{100}),
                 typed("Time", "3ms", TokenKind::Duration, 3ms)});
}

TEST_CASE("gram03_bar: unknown whole fields are skipped or kept keyless") {
    RecordSpec barAll                   = bar;
    barAll.keepUnknown                  = true;
    constexpr std::string_view pathLine = "Depth 4-5 | Eval 0 | Time 12s | E5 B2 A1 B1";
    std::vector<RecordField>   fields{typed("Depth", "4-5", TokenKind::Range, lex::Range{4, 5}),
                                    eval("Eval", "0", 0),
                                    typed("Time", "12s", TokenKind::Duration, 12000ms)};
    checkFields(bar, pathLine, fields);
    fields.push_back({"", "E5 B2 A1 B1", std::nullopt});
    checkFields(barAll, pathLine, fields);

    constexpr std::string_view rankLine =
        "(1) 34 (W 50.00, D 10.00, S 0.10) | V 1K | SD 12 | E5 B2";
    const auto visits = typed("V", "1K", TokenKind::Count, std::int64_t{1000});
    const auto sd     = typed("SD", "12", TokenKind::Natural, std::int64_t{12});
    checkFields(barAll, rankLine,
                {{"", "(1) 34 (W 50.00, D 10.00, S 0.10)", std::nullopt},
                 visits,
                 sd,
                 {"", "E5 B2", std::nullopt}});
    checkFields(bar, rankLine, {visits, sd});
    checkFields(
        barAll, "(2) 34 | 5-6 | E5 B2",
        {{"", "(2) 34", std::nullopt}, {"", "5-6", std::nullopt}, {"", "E5 B2", std::nullopt}});
    checkFields(barAll, "[Pondering] Depth 7-9 | Eval -M3 | Time 2h | H8",
                {{"", "[Pondering] Depth 7-9", std::nullopt},
                 typed("Eval", "-M3", TokenKind::Score, Score{Score::Kind::MatedIn, 3}),
                 typed("Time", "2h", TokenKind::Duration, 7200000ms),
                 {"", "H8", std::nullopt}});
    checkFields(bar, "OptiTime 873ms | MaxTime 970ms", {});
}

TEST_CASE("gram03_bar: whole values, empty fields and leading keys") {
    checkFields(bar, "Depth five | Eval x | Time soon",
                {{"Depth", "five", std::nullopt},
                 {"Eval", "x", std::nullopt},
                 {"Time", "soon", std::nullopt}});
    checkFields(bar, "Visit 100 200", {{"Visit", "100 200", std::nullopt}});
    checkFields(bar, "Depth | | ", {{"Depth", "", std::nullopt}});
    checkFields(bar, "Depth 4-5|Eval 0",
                {typed("Depth", "4-5", TokenKind::Range, lex::Range{4, 5}), eval("Eval", "0", 0)});

    RecordSpec leading = bar;
    leading.leadingKey = true;
    CHECK_FALSE(grammar::readRecord(leading, "(1) 34 | V 1K").has_value());
    CHECK_FALSE(grammar::readRecord(leading, " | | ").has_value());
    checkFields(leading, "Depth 4-5 | Eval 0",
                {typed("Depth", "4-5", TokenKind::Range, lex::Range{4, 5}), eval("Eval", "0", 0)});

    const RecordSpec textSpec{PairForm::Blank, "|", {{"path", TokenKind::Text}}};
    checkFields(textSpec, "path\tH8   G8 | path A1",
                {textField("path", "H8   G8"), textField("path", "A1")});
}

TEST_CASE("gram03_equals: quoted and unquoted ABOUT values") {
    constexpr std::string_view line =
        R"a(name="Rapfi", version="0.44 (g++, x)", author="Rapfi developers", country="China")a";
    checkFields(about, line,
                {textField("name", "Rapfi"),
                 {"version", "0.44 (g++, x)", std::nullopt},
                 {"author", "Rapfi developers", std::nullopt},
                 {"country", "China", std::nullopt}});
    RecordSpec known  = about;
    known.keepUnknown = false;
    checkFields(known, line, {textField("name", "Rapfi")});

    checkFields(about, R"(name="fake", version="1")",
                {textField("name", "fake"), {"version", "1", std::nullopt}});
    checkFields(about, R"(name="a",version="b")",
                {textField("name", "a"), {"version", "b", std::nullopt}});
    checkFields(about, R"(name="a", )", {textField("name", "a")});
    checkFields(about, R"(name="")", {textField("name", "")});
    checkFields(about, "name=Rapfi, version=1",
                {textField("name", "Rapfi"), {"version", "1", std::nullopt}});
    checkFields(about, "name=", {textField("name", "")});
}

TEST_CASE("gram03_equals: malformed fields fail the entire record") {
    for (const std::string_view line :
         {R"(name="x)", "OK", R"(version="1", name="x")", R"(name="a" version="b")", R"(name="a"x)",
          R"(="a")", R"(name="x", junk)", ""}) {
        CAPTURE(line);
        CHECK_FALSE(grammar::readRecord(about, line).has_value());
    }
    for (const std::string_view line : {"a=1 junk", R"(a="x"b=1)", "a = 1"}) {
        CAPTURE(line);
        CHECK_FALSE(grammar::readRecord(kv, line).has_value());
    }
}

TEST_CASE("gram03_equals: values are typed after unquoting") {
    const auto record = grammar::readRecord(kv, R"(a=1 b="x y" c=0.5 z=9)");
    REQUIRE(record.has_value());
    REQUIRE(record->fields.size() == 3U);
    CHECK(record->fields[0] == typed("a", "1", TokenKind::Int, std::int64_t{1}));
    CHECK(record->fields[1] == textField("b", "x y"));
    CHECK(record->fields[2].key == "c");
    CHECK(record->fields[2].text == "0.5");
    REQUIRE(record->get<double>("c") != nullptr);
    CHECK(*record->get<double>("c") == doctest::Approx(0.5));

    checkFields(kv, R"(a="7")", {typed("a", "7", TokenKind::Int, std::int64_t{7})});
    checkFields(kv, "a=x", {{"a", "x", std::nullopt}});
    checkFields(kv, "a= b=2", {{"a", "", std::nullopt}, textField("b", "2")});

    const RecordSpec piped{PairForm::Equals, "|", {{"a", TokenKind::Int}, {"b", TokenKind::Text}}};
    checkFields(piped, R"(a=1 | b="p | q")",
                {typed("a", "1", TokenKind::Int, std::int64_t{1}), textField("b", "p | q")});
}

TEST_CASE("gram03_spec: checks key names and field delimiters") {
    CHECK(grammar::checkRecordSpec(uci).has_value());
    CHECK(grammar::checkRecordSpec(bar).has_value());
    CHECK(grammar::checkRecordSpec(about).has_value());

    const RecordSpec invalid[] = {
        {PairForm::Blank, "", {{"", TokenKind::Int}}},
        {PairForm::Blank, "", {{"n", TokenKind::Int}, {"n", TokenKind::Int}}},
        {PairForm::Blank, "", {{"a b", TokenKind::Int}}},
        {PairForm::Blank, " "},
        {PairForm::Equals, ", "},
        {PairForm::Equals, ",", {{"a=b", TokenKind::Int}}},
        {PairForm::Equals, ",", {{R"(a"b)", TokenKind::Int}}},
        {PairForm::Equals, "="},
        {PairForm::Equals, "\""},
        {PairForm::Blank, "|", {{"a|b", TokenKind::Int}}}};
    for (const auto& spec : invalid) CHECK_FALSE(grammar::checkRecordSpec(spec).has_value());
}

TEST_CASE("gram03_spec: lookups and field views into the original input") {
    const std::string line   = "depth 5 pv 1,1 2,2";
    const auto        record = grammar::readRecord(uci, line);
    REQUIRE(record.has_value());
    CHECK(record->find("nope") == nullptr);
    REQUIRE(record->get<lex::Range>("depth") != nullptr);
    CHECK(*record->get<lex::Range>("depth") == lex::Range{5, std::nullopt});
    CHECK(record->get<std::string>("depth") == nullptr);
    checkViews(*record, line);

    RecordSpec barAll  = bar;
    barAll.keepUnknown = true;
    const auto keyless = grammar::readRecord(barAll, "E5 B2");
    REQUIRE(keyless.has_value());
    REQUIRE(keyless->fields.size() == 1U);
    CHECK(keyless->find("") == nullptr);
}

TEST_CASE("gram03_slot: a record slot matches and retains the Text token") {
    const auto        info  = infoShape();
    const std::string line  = "MESSAGE depth 10-14 ev -34 pv 7,7 8,8";
    const auto        match = grammar::matchShape(info, line);
    REQUIRE(match.has_value());
    const auto* record = match->record("r");
    REQUIRE(record != nullptr);
    REQUIRE(record->fields.size() == 3U);
    REQUIRE(record->get<lex::Range>("depth") != nullptr);
    CHECK(*record->get<lex::Range>("depth") == lex::Range{10, 14});
    REQUIRE(match->find("r") != nullptr);
    CHECK(*match->find("r") ==
          lex::Token{TokenKind::Text, std::string{"depth 10-14 ev -34 pv 7,7 8,8"}});
    CHECK(match->record("nope") == nullptr);
    checkViews(*record, line);

    CHECK_FALSE(grammar::matchShape(info, "MESSAGE hello").has_value());
    CHECK_FALSE(grammar::matchShape(info, "MESSAGE").has_value());
}

TEST_CASE("gram03_slot: bar records can begin with a keyless field or be empty") {
    RecordSpec barAll  = bar;
    barAll.keepUnknown = true;
    const LineShape normal =
        ShapeBuilder{"normal"}.keyword("MESSAGE").record("r", barAll).emit(CustomEvent{"normal"});
    const auto match = grammar::matchShape(normal, "MESSAGE (1) 34 | V 1K | SD 12 | E5 B2");
    REQUIRE(match.has_value());
    REQUIRE(match->record("r") != nullptr);
    CHECK(match->record("r")->fields ==
          std::vector<RecordField>{{"", "(1) 34", std::nullopt},
                                   typed("V", "1K", TokenKind::Count, std::int64_t{1000}),
                                   typed("SD", "12", TokenKind::Natural, std::int64_t{12}),
                                   {"", "E5 B2", std::nullopt}});

    const auto empty = grammar::matchShape(normal, "MESSAGE");
    REQUIRE(empty.has_value());
    REQUIRE(empty->record("r") != nullptr);
    CHECK(empty->record("r")->fields.empty());
}

TEST_CASE("gram03_slot: ShapeSet maps record fields and keeps terminal and fallback tiers") {
    const LineShape move =
        ShapeBuilder{"move"}.slot("at", TokenKind::Coord).map([](const ShapeMatch& match) {
            return SearchEvent{BestMoveEvent{*match.get<Coord>("at")}};
        });
    const LineShape aboutShape =
        ShapeBuilder{"about"}.record("f", about).map([](const ShapeMatch& match) {
            CustomEvent event{"about"};
            for (const auto& field : match.record("f")->fields) {
                event.fields.emplace_back(std::string{field.key}, Value{std::string{field.text}});
            }
            return SearchEvent{std::move(event)};
        });
    const auto moveMatch = grammar::matchShape(move, "7,7");
    REQUIRE(moveMatch.has_value());
    CHECK(moveMatch->record("at") == nullptr);

    ShapeSet set;
    REQUIRE(set.add(Tier::Terminal, move).has_value());
    REQUIRE(set.add(Tier::Builtin, aboutShape).has_value());
    const auto builtin = set.match(R"a(name="Rapfi", version="0.44 (g++, x)")a");
    CHECK(builtin.tier == Tier::Builtin);
    CHECK(builtin.event ==
          SearchEvent{CustomEvent{"about",
                                  {{"name", Value{std::string{"Rapfi"}}},
                                   {"version", Value{std::string{"0.44 (g++, x)"}}}}}});

    const auto terminal = set.match("7,7");
    CHECK(terminal.tier == Tier::Terminal);
    CHECK(terminal.event == SearchEvent{BestMoveEvent{Coord{7, 7}}});

    const auto fallback = set.match("OK");
    CHECK(fallback.tier == Tier::Fallback);
    CHECK(fallback.event == SearchEvent{UnparsedEvent{"OK"}});
}

TEST_CASE("gram03_slot: builder and shape validation enforce the record slot rules") {
    const LineShape built = ShapeBuilder{"x"}.keyword("M").record("r", uci).emit(CustomEvent{"x"});
    REQUIRE(built.slots.size() == 1U);
    CHECK(built.slots.back().kind == TokenKind::Text);
    REQUIRE(built.slots.back().record.has_value());
    CHECK(built.slots.back().record->keys.size() == 9U);
    CHECK(grammar::checkShape(infoShape()).has_value());

    const LineShape followed = ShapeBuilder{"followed"}
                                   .keyword("M")
                                   .record("r", uci)
                                   .slot("next", TokenKind::Int)
                                   .emit(CustomEvent{"followed"});
    const LineShape wrongKind{
        .name     = "kind",
        .head     = grammar::HeadKind::Keyword,
        .headText = "M",
        .slots    = {grammar::Slot{"r", TokenKind::Int, uci}},
        .toEvent  = [](const ShapeMatch&) { return SearchEvent{CustomEvent{"kind"}}; }};
    const RecordSpec invalid{PairForm::Blank, "", {{"", TokenKind::Int}}};
    const LineShape  badSpec =
        ShapeBuilder{"spec"}.keyword("M").record("r", invalid).emit(CustomEvent{"spec"});

    ShapeSet set;
    REQUIRE(set.add(Tier::Builtin, infoShape()).has_value());
    for (const auto* shape : {&followed, &wrongKind, &badSpec}) {
        const auto checked = grammar::checkShape(*shape);
        REQUIRE_FALSE(checked.has_value());
        CHECK(checked.error().starts_with("shape '" + shape->name + "':"));
        CHECK(checked.error().contains("'r'"));
        CHECK_FALSE(set.add(Tier::Builtin, *shape).has_value());
        CHECK(set.size(Tier::Builtin) == 1U);
    }
    CHECK(grammar::checkShape(badSpec).error().contains("a key name is empty"));
}
