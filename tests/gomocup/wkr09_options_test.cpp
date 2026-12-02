#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/engine/deadline_engine.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/transport/pump_transport.hpp"

namespace {

using namespace gomo;

struct Sink final : EventSink {
    void onEvent(const SearchEvent&) override {}
};

}  // namespace

TEST_CASE("wkr09_option: the loader checks the typed schema, default and setter") {
    profile::Profile profile;
    const auto       result = profile::load("options.ext", R"(
option level type=int min=0 max=100 default=50 setter="INFO STRENGTH {value}"
option ratio type=double min=0.5 max=1.5 default=1 setter="RATE {value}"
option detail type=bool default=off setter="DETAIL {value}"
option label type=string default="with spaces" setter="LABEL {value} END"
option level type=int setter="DUPLICATE {value}"
option wrongBounds type=int min=5 max=4 setter="INVALID {value}"
option wrongDefault type=int min=5 default=4 setter="INVALID {value}"
option wrongType type=bool max=true setter="INVALID {value}"
option noSetter type=int
option doubleSlot type=int setter="INVALID {value} {value}"
option pvCount type=double setter="INVALID {value}"
)",
                                            profile);
    CHECK(result.errors.size() == 7);
    CHECK(result.unknown.empty());
    REQUIRE(profile.options.definitions.size() == 4);
    const auto& defs = profile.options.definitions;
    CHECK(defs[0].schema.defaultValue == Value{std::int64_t{50}});
    CHECK(defs[1].schema.defaultValue == Value{1.0});
    CHECK(defs[2].schema.defaultValue == Value{false});
    CHECK(defs[3].schema.defaultValue == Value{std::string{"with spaces"}});
    CHECK(profile::optionLine(defs[1], 0.5) == "RATE 0.5");
    CHECK_FALSE(profile::optionLine(defs[1], std::numeric_limits<double>::infinity()));
    CHECK(profile::optionLine(defs[2], true) == "DETAIL 1");
    CHECK(profile::optionLine(defs[3], *defs[3].schema.defaultValue) == "LABEL with spaces END");
    CHECK_FALSE(profile::optionLine(defs[3], std::string{"bad\nEND"}));
}

TEST_CASE("wkr09_option: setOption writes a valid setting and refuses invalid or busy calls") {
    profile::Profile profile;
    REQUIRE(profile::load("options.ext", R"(
capabilities max_multi_pv=4
option level type=int min=0 max=100 default=50 setter="INFO STRENGTH {value}"
option pvCount type=int max=8 setter="SET_PV {value}"
)",
                          profile)
                .errors.empty());
    std::vector<std::string> lines;
    bool                     fail = false;
    PumpTransport  transport([&](std::string_view line) -> std::expected<void, TransportError> {
        if (fail) return std::unexpected(TransportError::IoError);
        lines.emplace_back(line);
        return {};
    });
    Sink           sink;
    GomocupEngine  engine(transport, {}, {}, {}, encode::gomocupBlocks(),
                          profile.capabilities.resolve(), profile.options);
    DeadlineEngine deadline(engine);
    EnginePort&    port = deadline;
    using enum EngineError;
    CHECK(port.setOption("level", 90) == std::unexpected(NotReady));
    REQUIRE(engine.open());
    CHECK(port.setOption("missing", 90) == std::unexpected(Unsupported));
    CHECK(port.setOption("level", 90.0) == std::unexpected(Unsupported));
    CHECK(port.setOption("level", 101) == std::unexpected(Unsupported));
    CHECK(port.setOption("pvCount", 0) == std::unexpected(Unsupported));
    CHECK(port.setOption("pvCount", 5) == std::unexpected(Unsupported));
    CHECK(lines.empty());
    REQUIRE(port.setOption("level", 100));
    REQUIRE(port.setOption("pvCount", 4));
    CHECK(lines == std::vector<std::string>{"INFO STRENGTH 100", "SET_PV 4"});

    const auto position = Position::create(15, 15);
    REQUIRE(position);
    REQUIRE(port.startSearch(*position, {}, sink));
    const auto before = lines;
    CHECK(engine.setOption("level", 90) == std::unexpected(Busy));
    CHECK(port.setOption("level", 90) == std::unexpected(Busy));
    transport.feed("7,7");
    CHECK(transport.pump() == 1);
    CHECK(lines == before);
    fail = true;
    CHECK(port.setOption("level", 90) == std::unexpected(TransportFailed));
    fail = false;
    REQUIRE(port.setOption("level", 90));
    CHECK(lines.back() == "INFO STRENGTH 90");
    transport.close();
    CHECK(port.setOption("level", 90) == std::unexpected(NotReady));
}

TEST_CASE("wkr09_limits: mapped limits produce the legacy wire and absent limits emit nothing") {
    profile::Profile profile;
    const auto       loaded = profile::load("limits.ext", R"(
option turn type=int default=0 setter="INFO timeout_turn {value}"
option match type=int setter="INFO timeout_match {value}"
option depth type=int setter="INFO max_depth {value}"
option nodes type=int setter="INFO max_node {value}"
limit maxNodes option=nodes
limit turnTime option=turn
limit maxDepth option=depth
limit matchTime option=match
)",
                                            profile);
    REQUIRE(loaded.errors.empty());
    CHECK(loaded.unknown.empty());

    auto position = Position::create(15, 10);
    REQUIRE(position);
    REQUIRE(position->play({7, 5}));
    using namespace std::chrono_literals;
    const Limits limits{
        .turnTime = 125ms, .matchTime = 3500ms, .maxDepth = 18, .maxNodes = 9007199254740993LL};
    const SearchRequest request{Rules{}, *position, limits};
    const auto          legacy = encode::defaultGomocupRequest(request);
    REQUIRE(legacy);
    CHECK(*legacy == std::vector<std::string>{"RECTSTART 15,10", "INFO rule 0",
                                              "INFO timeout_turn 125", "INFO timeout_match 3500",
                                              "INFO max_depth 18", "INFO max_node 9007199254740993",
                                              "BOARD", "7,5,2", "DONE"});
    CHECK(encode::gomocupRequestWithOptions(request, profile.options) == legacy);
    CHECK(encode::gomocupLimitLines({}, profile.options) == std::vector<std::string>{});
    auto fallback = profile.options;
    fallback.limitOptions.clear();
    CHECK(encode::gomocupRequestWithOptions(request, fallback) == legacy);
}

TEST_CASE("wkr09_limits: search uses mapped wire keys and refuses invalid limits before writing") {
    profile::Profile profile;
    const auto       loaded = profile::load("limits.ext", R"(
option budget type=int min=1 max=100 setter="BUDGET {value}"
option detail type=bool setter="DETAIL {value}"
limit turnTime option=budget
limit maxNodes option=missing
limit maxDepth option=detail
limit turnTime option=budget
limit wrongName option=budget
)",
                                            profile);
    CHECK(loaded.errors.size() == 4);
    REQUIRE(profile.options.limitOptions.size() == 1);

    std::vector<std::string> lines;
    PumpTransport transport([&](std::string_view line) -> std::expected<void, TransportError> {
        lines.emplace_back(line);
        return {};
    });
    Sink          sink;
    GomocupEngine engine(transport, {}, {}, {}, encode::gomocupBlocks(),
                         GomocupEngine::defaultCapabilities(), profile.options);
    REQUIRE(engine.open());
    const auto position = Position::create(15, 15);
    REQUIRE(position);
    using namespace std::chrono_literals;
    CHECK(engine.startSearch(*position, {.turnTime = 101ms}, sink) ==
          std::unexpected(EngineError::Unsupported));
    CHECK(engine.startSearch(*position, {.turnTime = 100ms, .maxDepth = 4}, sink) ==
          std::unexpected(EngineError::Unsupported));
    CHECK(lines.empty());
    REQUIRE(engine.startSearch(*position, {.turnTime = 100ms}, sink));
    CHECK(lines == std::vector<std::string>{"START 15", "INFO rule 0", "BUDGET 100", "BEGIN"});
    transport.feed("7,7");
    CHECK(transport.pump() == 1);
}
