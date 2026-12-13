// WKR-16: conditional request steps (ADR-13).
#include <doctest.h>

#include <string>
#include <vector>

#include "../support/search_requests.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/request.hpp"

namespace {

using namespace gomo;
using Lines = std::vector<std::string>;

TEST_CASE("wkr16_unless: when and unless gate whole lines, loops and blocks") {
    profile::Profile profile;
    const auto       loaded = profile::load("guards.ext", R"(
capabilities max_multi_pv=4
request line="START {width}"
request when=rect unless=multi_pv line="RECT"
request unless=always line="NEVER"
request unless=multi_pv each=root_exclusion line="SKIP {coord}"
request when=square unless=multi_pv block=BOARD move="{coord},{stone}" terminator=DONE
request unless=multi_pv line=BEGIN
request when=multi_pv unless=rect block=EXCLUDE each=root_exclusion entry="{coord}" terminator=END
request when=multi_pv line="SEARCH {multi_pv}"
)",
                                            profile);
    REQUIRE(loaded.errors.empty());
    auto request      = test::makeRequest(Rules{}, *Position::create(15, 15), {}, {{1, 2}, {3, 4}});
    const auto single = profile::encodeRequest(profile, request);
    REQUIRE(single);
    CHECK(*single == Lines{"START 15", "SKIP 1,2", "SKIP 3,4", "BOARD", "DONE", "BEGIN"});

    request.multiPv  = 2;
    const auto multi = profile::encodeRequest(profile, request);
    REQUIRE(multi);
    CHECK(*multi == Lines{"START 15", "EXCLUDE", "1,2", "3,4", "END", "SEARCH 2"});
}

TEST_CASE("wkr16_unless: a skipped loop cannot satisfy required root exclusions") {
    profile::Profile profile;
    REQUIRE(
        profile::load("loop.ext", "request unless=square each=root_exclusion line={coord}", profile)
            .errors.empty());
    const auto request = test::makeRequest(Rules{}, *Position::create(15, 15), {}, {{1, 2}});
    const auto result  = profile::encodeRequest(profile, request);
    REQUIRE_FALSE(result);
    CHECK(result.error() == EngineError::Unsupported);
}

TEST_CASE("wkr16_unless: existing profiles keep their output without unless") {
    profile::Profile profile;
    const auto       loaded = profile::load("legacy.ext", R"(
request line="START {width}"
request when=has_root_exclusions each=root_exclusion line="SKIP {coord}"
request when=empty_board block=BOARD move="{coord},{stone}" terminator=DONE
)",
                                            profile);
    REQUIRE(loaded.errors.empty());
    const auto request = test::makeRequest(Rules{}, *Position::create(15, 15), {}, {{1, 2}});
    const auto result  = profile::encodeRequest(profile, request);
    REQUIRE(result);
    CHECK(*result == Lines{"START 15", "SKIP 1,2", "BOARD", "DONE"});
}

TEST_CASE("wkr16_loader: unknown exclusions identify the condition and its source line") {
    profile::Profile profile;
    const auto       loaded = profile::load("bad.ext",
                                            "request line=START\n"
                                                  "request when=square unless=missing line=BEGIN\n",
                                            profile);
    REQUIRE(loaded.errors.size() == 1);
    CHECK(loaded.errors.front().message() == "bad.ext:2: unknown request condition 'missing'");
    CHECK(profile.request.steps.size() == 1);
}

TEST_CASE("wkr16_loader: limits cannot silently ignore an exclusion") {
    profile::Profile profile;
    const auto       loaded =
        profile::load("limits.ext", "request unless=always limits=options", profile);
    REQUIRE(loaded.errors.size() == 1);
    CHECK(profile.request.steps.empty());
}

}  // namespace
