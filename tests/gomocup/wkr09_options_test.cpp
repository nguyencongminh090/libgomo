#include <doctest.h>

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
