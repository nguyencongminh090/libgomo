// EP-04: a profile's shapes on the Gomocup parse side (include/gomo/gomocup/gomocup_profile.hpp).
#include "gomo/gomocup/gomocup_profile.hpp"

#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>
#include <variant>

#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/parse/gomocup_parser.hpp"

using namespace gomo;

namespace {

profile::Profile loaded(std::string_view text) {
    profile::Profile p;
    const auto       result = profile::load("t.ext", text, p);
    REQUIRE(result.errors.empty());
    return p;
}

// Plays the engine: say() feeds the adapter's reader path; writes are dropped.
class ScriptTransport final : public Transport {
  public:
    std::expected<void, TransportError> start(TransportListener& l) override {
        listener_ = &l;
        return {};
    }
    std::expected<void, TransportError> writeLine(std::string_view) override { return {}; }
    void                                close() override {}
    void                                say(std::string_view line) { listener_->onLine(line); }

  private:
    TransportListener* listener_ = nullptr;
};

struct Collect final : EventSink {
    void                     onEvent(const SearchEvent& e) override { events.push_back(e); }
    std::vector<SearchEvent> events;
};

}  // namespace

TEST_CASE("ep04_gomocup through GomocupEngine's seam a profile shape reports, a move still ends") {
    const auto profile = loaded("parse all regex=\".\"\n");
    auto       built   = gomocupProfileParser(profile);
    REQUIRE(built.has_value());
    ScriptTransport t;
    GomocupEngine   e{t, parse::chainParsers(*built, parse::parseGomocupLine)};
    REQUIRE(e.open());
    Collect sink;
    REQUIRE(e.startSearch(Position::create(15, 15).value(), Limits{}, sink));
    t.say("MESSAGE hello");
    CHECK(e.startSearch(Position::create(15, 15).value(), Limits{}, sink).error() ==
          EngineError::Busy);
    t.say("7,7");
    REQUIRE(sink.events.size() == 2);
    CHECK(sink.events[0] == SearchEvent{CustomEvent{"all", {}}});
    CHECK(sink.events[1] == SearchEvent{BestMoveEvent{Coord{7, 7}}});
    // The search ended: a new one is accepted.
    CHECK(e.startSearch(Position::create(15, 15).value(), Limits{}, sink).has_value());
}

TEST_CASE("ep04_gomocup the terminal samples are moves, SWAP, ERROR and an ABOUT reply") {
    const auto samples = gomocupTerminalSamples();
    REQUIRE(samples.size() == 9);
    CHECK(samples.front() == "7,7");
    CHECK(std::ranges::contains(samples, std::string_view{"SWAP"}));
    CHECK(std::ranges::contains(samples, std::string_view{"ERROR No valid analyze move"}));
    CHECK(samples.back().starts_with("name=\"Rapfi\""));
}

TEST_CASE("ep04_gomocup shapes matching a terminal sample are dropped with their source") {
    auto       profile = loaded("parse keep regex=\"^MESSAGE A (\\d+)$\" fields=n:int\n"
                                      "parse moves regex=\"^(\\d+),\\d+$\" fields=x:int\n"
                                      "parse any regex=\"ERROR\"\n"
                                      "parse typed regex=\"^(\\w+)$\" fields=n:int\n"
                                      "parse sly regex=\"^1[0-25-8],\"\n"
                                      "parse about2 regex=\"^name=\"\n");
    const auto errors  = dropGomocupTerminalShapes(profile);
    REQUIRE(errors.size() == 4);
    CHECK(errors[0].message() ==
          "t.ext:2: parse rule 'moves' matches the Gomocup line '7,7' (a rule may not claim "
          "moves, SWAP, ERROR or the ABOUT reply)");
    CHECK(errors[1].source.line == 3);
    // Field types are ignored: `SWAP` is no int, the pattern still claims it.
    CHECK(errors[2].message() ==
          "t.ext:4: parse rule 'typed' matches the Gomocup line 'SWAP' (a rule may not claim "
          "moves, SWAP, ERROR or the ABOUT reply)");
    CHECK(errors[3].source.line == 6);
    REQUIRE(profile.shapes.size() == 2);
    CHECK(profile.shapes[0].name == "keep");
    CHECK(profile.shapes[1].name == "sly");

    profile::Profile bad;
    bad.shapes.push_back(profile::ShapeDef{.name = "broken", .pattern = "("});
    CHECK(dropGomocupTerminalShapes(bad).empty());
    CHECK(bad.shapes.size() == 1);
}

TEST_CASE("ep04_gomocup the parser never lets a profile shape claim a terminal line") {
    const auto profile = loaded("parse all regex=\".\"\n"
                                "parse n regex=\"^MESSAGE N (\\d+)$\" fields=n:int\n");
    auto       built   = gomocupProfileParser(profile);
    REQUIRE(built.has_value());
    const parse::LineParser& extra   = *built;
    const auto               chained = parse::chainParsers(extra, parse::parseGomocupLine);
    for (std::string_view line : {"7,7", "12,3", "0,0", "SWAP", "ERROR", "ERROR x"}) {
        CHECK_MESSAGE(std::holds_alternative<UnparsedEvent>(extra(line)), line);
        CHECK_MESSAGE(chained(line) == parse::parseGomocupLine(line), line);
        CHECK_MESSAGE(isTerminal(chained(line)), line);
    }
    CHECK(extra("MESSAGE N 5") == SearchEvent{CustomEvent{"all", {}}});
    CHECK(extra("MESSAGE x") == SearchEvent{CustomEvent{"all", {}}});
    CHECK(std::holds_alternative<UnparsedEvent>(extra("")));
}

TEST_CASE("ep04_gomocup lines the protect parser reads are kept from profile shapes") {
    const auto              profile = loaded("parse about2 regex=\"^name=\"\n");
    const parse::LineParser about   = [](std::string_view line) -> SearchEvent {
        if (line.starts_with("name=\"Rapfi\"")) return CustomEvent{"about", {}};
        return UnparsedEvent{std::string{line}};
    };
    auto withGuard = gomocupProfileParser(profile, about);
    auto without   = gomocupProfileParser(profile);
    REQUIRE(withGuard.has_value());
    REQUIRE(without.has_value());
    constexpr std::string_view reply = R"(name="Rapfi", version="1")";
    CHECK(std::holds_alternative<UnparsedEvent>((*withGuard)(reply)));
    CHECK((*without)(reply) == SearchEvent{CustomEvent{"about2", {}}});
    CHECK((*withGuard)(R"(name="other")") == SearchEvent{CustomEvent{"about2", {}}});
}

TEST_CASE("ep04_gomocup an empty profile gives an empty parser and a bad one an error") {
    auto empty = gomocupProfileParser(profile::Profile{});
    REQUIRE(empty.has_value());
    CHECK(!*empty);

    profile::Profile bad;
    bad.shapes.push_back(profile::ShapeDef{
        .name = "broken", .pattern = "(", .map = profile::EventMap{.tag = "broken"}});
    auto built = gomocupProfileParser(bad);
    REQUIRE(!built.has_value());
    CHECK(built.error().starts_with("broken: bad regex: "));
}

TEST_CASE("ep04_gomocup copies of the parser run on two reader threads") {
    const auto profile = loaded("parse n regex=\"^MESSAGE N (\\d+)$\" fields=n:int\n");
    auto       built   = gomocupProfileParser(profile);
    REQUIRE(built.has_value());
    const parse::LineParser copy = *built;
    auto                    run  = [](const parse::LineParser& parser, int base, int& wrong) {
        for (int i = 0; i < 2000; ++i) {
            const auto value = std::int64_t{base + i};
            if (parser("MESSAGE N " + std::to_string(value)) !=
                SearchEvent{CustomEvent{"n", {{"n", Value{value}}}}}) {
                ++wrong;
            }
            if (!isTerminal(parse::chainParsers(parser, parse::parseGomocupLine)("7,7"))) ++wrong;
        }
    };
    int         wrongA = 0;
    int         wrongB = 0;
    std::thread a([&] { run(*built, 0, wrongA); });
    std::thread b([&] { run(copy, 100000, wrongB); });
    a.join();
    b.join();
    CHECK(wrongA == 0);
    CHECK(wrongB == 0);
}
