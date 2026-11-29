// GRAM-08: gomo-cli parse rules as tier-2 shapes; tier 1 guards terminal lines and ABOUT.
#include <doctest.h>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"
#include "legacy_ext_rules.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace gomo::cli;
using namespace gomo::cli::legacy_ext;
using gomo::BestMoveEvent;
using gomo::Coord;
using gomo::CustomEvent;
using gomo::SearchEvent;
using gomo::UnparsedEvent;
using gomo::Value;

namespace {

constexpr std::string_view kSixRules =
    "parse realtime regex=\"^MESSAGE REALTIME (\\w+) (\\d+),(\\d+)\" "
    "fields=kind:string,x:int,y:int\n"
    "parse threads regex=\"^MESSAGE INFO MAX_THREAD_NUM (\\d+)$\" fields=n:int\n"
    "parse moves regex=\"^\\d+,\\d+$\"\n"
    "parse any regex=\"ERROR\"\n"
    "parse swap regex=\"^SW\"\n"
    "parse about2 regex=\"^name=\"\n";

std::vector<ExtParseRule> loadRules(std::string_view text) {
    Extensions ext;
    const auto errors = parseExtensionFile("t.ext", text, ext);
    REQUIRE_MESSAGE(errors.empty(), (errors.empty() ? "" : errors.front().message()));
    return ext.parseRules;
}

}  // namespace

TEST_CASE("gram08_field: fieldValue gives today's value for every type and input") {
    struct FieldCase {
        ExtType              type;
        std::string_view     input;
        std::optional<Value> expected;
    };
    const FieldCase pinned[] = {
        {ExtType::Coord, "3,4", Value{Coord{3, 4}}},
        {ExtType::Coord, "d4", std::nullopt},
        {ExtType::Coord, "1023,1023", Value{Coord{1023, 1023}}},
        {ExtType::Coord, "1024,0", std::nullopt},
        {ExtType::Coord, "-1,2", std::nullopt},
        {ExtType::Coord, "+1,2", std::nullopt},
        {ExtType::Coord, "3,4,5", std::nullopt},
        {ExtType::Coord, " 3,4", std::nullopt},
        {ExtType::Coord, "3,", std::nullopt},
        {ExtType::Coord, ",", std::nullopt},
        {ExtType::Coord, "07,07", Value{Coord{7, 7}}},
        {ExtType::Int, "1.5", std::nullopt},
        {ExtType::Int, "-5", Value{std::int64_t{-5}}},
        {ExtType::Int, "+5", std::nullopt},
        {ExtType::Int, "", std::nullopt},
        {ExtType::Int, " 3", std::nullopt},
        {ExtType::Int, "0x1A", std::nullopt},
        {ExtType::Int, "9223372036854775808", std::nullopt},
        {ExtType::Double, "12.5", Value{12.5}},
        {ExtType::Double, "1e3", Value{1000.0}},
        {ExtType::Double, "inf", std::nullopt},
        {ExtType::Double, "nan", std::nullopt},
        {ExtType::Double, "", std::nullopt},
        {ExtType::Double, ".", std::nullopt},
        {ExtType::Double, "1e999", std::nullopt},
        {ExtType::Bool, "yes", Value{true}},
        {ExtType::String, "", Value{std::string{}}},
    };
    constexpr ExtType          types[] = {ExtType::Int,   ExtType::Double, ExtType::Bool,
                                          ExtType::Coord, ExtType::Coords, ExtType::String};
    constexpr std::string_view extra[] = {"0",   "1",  "true", "off",   "maybe",
                                          "0,0", "h8", "-0",   "1.25M", "9223372036854775807"};

    const auto checkLegacy = [&](std::string_view input) {
        for (const ExtType type : types) {
            CHECK_MESSAGE(fieldValue(type, input) == legacy::fieldValue(type, input), "type ",
                          static_cast<int>(type), ", input '", input, "'");
        }
    };
    for (const auto& [type, input, expected] : pinned) {
        checkLegacy(input);
        CHECK_MESSAGE(fieldValue(type, input) == expected, input);
    }
    for (const std::string_view input : extra) checkLegacy(input);
}

TEST_CASE("gram08_same: extension rules parse every line as before") {
    const std::string fixtureDir = GOMO_FIXTURE_DIR;
    const std::string rapfiPath =
        std::string{GOMO_FIXTURE_DIR} + "/../../../apps/gomo-cli/examples/rapfi.ext";
    std::ifstream rapfi(rapfiPath, std::ios::binary);
    REQUIRE(rapfi);
    const std::string rapfiText{std::istreambuf_iterator<char>{rapfi}, {}};
    const auto        rapfiRules = loadRules(rapfiText);
    const auto        sixRules   = loadRules(kSixRules);
    REQUIRE(rapfiRules.size() == 5);
    REQUIRE(sixRules.size() == 6);

    std::vector<std::string> lines{
        "MESSAGE REALTIME BEST 7,8",
        "MESSAGE INFO MAX_THREAD_NUM 256",
        "MESSAGE INFO MAX_THREAD_NUM x",
        "7,7",
        "12,3",
        "0,0",
        "SWAP",
        "ERROR",
        "ERROR No valid analyze move",
        "ERROR\tfoo",
        R"(name="fake", version="1")",
        R"(name="a",version="b")",
        "12,3 is not a move",
        "",
        "  ",
        "MESSAGE Transposition table full: 12.5%",
        "FORBID 07070808.",
        "MESSAGE VCN Mode enabled: VCF",
        "MESSAGE INFO MAX_HASH_SIZE 1024",
    };
    for (const char* name : {"rapfi-brief-default.txt", "rapfi-nbest-normal.txt",
                             "rapfi-normal-partial.txt", "rapfi-ucilike-partial.txt"}) {
        std::ifstream fixture(fixtureDir + "/" + name, std::ios::binary);
        REQUIRE_MESSAGE(fixture.is_open(), name);
        for (std::string line; std::getline(fixture, line);) {
            if (line.ends_with('\r')) line.pop_back();
            lines.push_back(line);
        }
    }

    for (const auto* rules : {&rapfiRules, &sixRules}) {
        const auto ext       = extensionLineParser(*rules);
        const auto oldExt    = legacy::extensionLineParser(*rules);
        const auto parser    = gomocupLineParser(ext);
        const auto oldParser = gomocupLineParser(oldExt);
        for (const auto& line : lines) {
            CHECK_MESSAGE(ext(line) == oldExt(line), line);
            CHECK_MESSAGE(parser(line) == oldParser(line), line);
        }
    }
}

TEST_CASE("gram08_terminal: a rule aimed at a terminal line loads unchecked and never claims it") {
    const auto rules   = loadRules(R"(parse all regex="."
parse moves regex="^\d+,\d+$"
parse any regex="ERROR"
parse swap regex="^SW"
)");
    const auto ext     = extensionLineParser(rules);
    const auto parser  = gomocupLineParser(ext);
    const auto builtin = gomocupLineParser();
    for (const std::string_view line : {"7,7", "12,3", "0,0", "14,14", "SWAP", "ERROR", "ERROR x",
                                        "ERROR No valid analyze move"}) {
        CHECK_MESSAGE(std::holds_alternative<UnparsedEvent>(ext(line)), line);
        const auto event = parser(line);
        CHECK_MESSAGE(event == builtin(line), line);
        CHECK_MESSAGE(gomo::isTerminal(event), line);
    }
    const SearchEvent all = CustomEvent{.tag = "all"};
    CHECK(ext("MESSAGE x") == all);
    CHECK(ext("ERROR\tfoo") == all);
}

TEST_CASE("gram08_about: the ABOUT reply stays protected from user rules") {
    const auto ext    = extensionLineParser(loadRules("parse about2 regex=\"^name=\"\n"));
    const auto parser = gomocupLineParser(ext);
    constexpr std::string_view reply =
        R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")";
    CHECK(std::holds_alternative<UnparsedEvent>(ext(reply)));
    const auto  event = parser(reply);
    const auto* about = std::get_if<CustomEvent>(&event);
    REQUIRE(about);
    CHECK(about->tag == "about");
    CHECK(about->fields.size() == 4);

    constexpr std::string_view compact = R"(name="a",version="b")";
    const SearchEvent          about2  = CustomEvent{.tag = "about2"};
    CHECK(ext(compact) == about2);
    CHECK(parser(compact) == about2);
}

TEST_CASE("gram08_warn: a rule aimed at a terminal line is reported at load and removed") {
    auto       rules  = loadRules(kSixRules);
    const auto errors = checkGomocupParseRules(rules);
    REQUIRE(errors.size() == 4);
    CHECK(errors[0].source.line == 3);
    CHECK(errors[1].source.line == 4);
    CHECK(errors[2].source.line == 5);
    CHECK(errors[3].source.line == 6);
    CHECK(errors[0].message() ==
          "t.ext:3: parse rule 'moves' matches the Gomocup line '7,7' (a rule may not claim "
          "moves, SWAP, ERROR or the ABOUT reply)");
    CHECK(rules.size() == 2);

    auto sly = loadRules("parse sly regex=\"^1[0-25-8],\"\n");
    CHECK(checkGomocupParseRules(sly).empty());
    const auto parser = gomocupLineParser(extensionLineParser(sly));
    CHECK(std::holds_alternative<BestMoveEvent>(parser("12,3")));
}

TEST_CASE("gram08_samples: every warning sample is a line tier 1 protects") {
    const auto                 ext = extensionLineParser(loadRules("parse all regex=\".\"\n"));
    constexpr std::string_view samples[] = {
        "7,7",
        "0,0",
        "14,14",
        "19,19",
        "SWAP",
        "ERROR",
        "ERROR Unknown command: YXVCF",
        "ERROR No valid analyze move",
        R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")",
    };
    for (const auto line : samples) {
        CHECK_MESSAGE(std::holds_alternative<UnparsedEvent>(ext(line)), line);
    }
}

TEST_CASE("gram08_samples_list: tier 1 protects every terminal sample") {
    const auto ext = extensionLineParser(loadRules("parse all regex=\".\"\n"));
    REQUIRE(!gomocupTerminalSamples().empty());
    for (const std::string_view line : gomocupTerminalSamples()) {
        CHECK_MESSAGE(std::holds_alternative<UnparsedEvent>(ext(line)), line);
    }
}
