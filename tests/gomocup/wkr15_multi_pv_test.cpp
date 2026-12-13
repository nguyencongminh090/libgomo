// WKR-15: per-search multiPv in SearchRequest and the profile request script (ADR-13).
#include <doctest.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../support/search_requests.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/request.hpp"

namespace {

using namespace gomo;
using Lines = std::vector<std::string>;

profile::Profile loadProfile(const std::string& name, const std::string& text) {
    profile::Profile profile;
    const auto       loaded = profile::load(name, text, profile);
    REQUIRE(loaded.errors.empty());
    return profile;
}

profile::Profile loadRapfiV3Profile() {
    std::ifstream file(GOMO_WKR07_PROFILE);
    REQUIRE(file.is_open());
    return loadProfile("rapfi-v3.ext", std::string{std::istreambuf_iterator<char>{file}, {}});
}

SearchRequest emptyBoardRequest(int multiPv) {
    auto pos = Position::create(15, 15);
    REQUIRE(pos);
    return test::makeRequest(Rules{}, std::move(*pos), {}, {}, multiPv);
}

bool hasLinePrefix(const Lines& lines, std::string_view prefix) {
    for (const auto& line : lines) {
        if (line.starts_with(prefix)) return true;
    }
    return false;
}

}  // namespace

TEST_CASE("wkr15_multi_pv_encode: rapfi-v3 sends YXNBEST only for more than one PV") {
    const auto profile = loadRapfiV3Profile();
    const auto three   = profile::encodeRequest(profile, emptyBoardRequest(3));
    REQUIRE(three);
    CHECK(std::ranges::contains(*three, "YXNBEST 3"));

    const auto one = profile::encodeRequest(profile, emptyBoardRequest(1));
    REQUIRE(one);
    CHECK_FALSE(hasLinePrefix(*one, "YXNBEST"));
    // A request built without multiPv keeps the single-PV default.
    CHECK(test::makeRequest(Rules{}, *Position::create(15, 15)).multiPv == 1);
}

TEST_CASE("wkr15_multi_pv_cap: a request above the declared maxMultiPv is refused") {
    const auto profile = loadRapfiV3Profile();
    REQUIRE(profile.capabilities.maxMultiPv.has_value());
    CHECK(*profile.capabilities.maxMultiPv == 8);

    CHECK(profile::encodeRequest(profile, emptyBoardRequest(8)));
    const auto over = profile::encodeRequest(profile, emptyBoardRequest(9));
    REQUIRE_FALSE(over);
    CHECK(over.error() == EngineError::Unsupported);
    CHECK_FALSE(profile::encodeRequest(profile, emptyBoardRequest(0)));
}

TEST_CASE("wkr15_multi_pv_cap: no declared cap or no multi_pv step refuses multiPv > 1") {
    const std::string script = "rule-map board=freestyle opening=free value=0\n"
                               "request line=\"START {width}\"\n"
                               "request when=multi_pv line=\"YXNBEST {multi_pv}\"\n";
    // The profile has a multi_pv step but declares no cap: single PV only.
    const auto undeclared = loadProfile("nocap.ext", script);
    CHECK(profile::encodeRequest(undeclared, emptyBoardRequest(1)));
    CHECK_FALSE(profile::encodeRequest(undeclared, emptyBoardRequest(2)));

    // A cap without a step that sends the count must not silently drop the request.
    const auto noStep = loadProfile("nostep.ext", "capabilities max_multi_pv=4\n"
                                                  "rule-map board=freestyle opening=free value=0\n"
                                                  "request line=\"START {width}\"\n");
    CHECK(profile::encodeRequest(noStep, emptyBoardRequest(1)));
    CHECK_FALSE(profile::encodeRequest(noStep, emptyBoardRequest(2)));
}

TEST_CASE("wkr15_multi_pv_loader: {multi_pv} is allowed only under when=multi_pv") {
    profile::Profile profile;
    const auto loaded = profile::load("bad.ext", "request line=\"YXNBEST {multi_pv}\"\n", profile);
    CHECK_FALSE(loaded.errors.empty());
}

namespace {

SearchRequest wallRequest(int stones, int distance, int multiPv = 1) {
    auto pos = Position::create(15, 15, BoardLayout{.blocked = {{0, 0}}});
    REQUIRE(pos);
    for (int i = 0; i < stones; ++i) REQUIRE(pos->play({7 + i, 7}));
    auto request                  = test::makeRequest(Rules{}, std::move(*pos), {}, {}, multiPv);
    request.minSecondMoveDistance = distance;
    return request;
}

}  // namespace

TEST_CASE("wkr17_encode: walls do not count as stones and only the distance command searches") {
    const auto profile = loadRapfiV3Profile();
    const auto black   = profile::encodeRequest(profile, wallRequest(2, 4));
    REQUIRE(black);
    CHECK(*black == Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "YXBOARD", "7,7,1", "8,7,2",
                          "0,0,3", "DONE", "YXPLAYSELF 4"});
    const auto white = profile::encodeRequest(profile, wallRequest(1, 4));
    REQUIRE(white);
    CHECK(*white == Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "YXBOARD", "7,7,2", "0,0,3",
                          "DONE", "YXOPPDIST 4"});
}

TEST_CASE("wkr17_loader: distance needs a matching condition and a command that uses it") {
    profile::Profile invalid;
    CHECK_FALSE(profile::load("bad.ext", "request line=\"D {min_second_move_distance}\"", invalid)
                    .errors.empty());
    const auto skipped = loadProfile("skip.ext", R"(
request line=START
request when=second_move_white unless=square line="D {min_second_move_distance}"
)");
    auto       request = emptyBoardRequest(1);
    REQUIRE(request.position.play({7, 7}));
    request.minSecondMoveDistance = 4;
    CHECK_FALSE(profile::encodeRequest(skipped, request));
    CHECK_FALSE(profile::encodeRequest(loadRapfiV3Profile(), wallRequest(1, -1)));
}

TEST_CASE("wkr17_other: distance overrides three PVs only on the two applicable turns") {
    const auto profile = loadRapfiV3Profile();
    for (int stones : {0, 1, 2, 3, 4}) {
        CAPTURE(stones);
        const auto unrestricted = profile::encodeRequest(profile, wallRequest(stones, 0, 3));
        REQUIRE(unrestricted);
        REQUIRE(unrestricted->size() >= 5);
        CHECK(unrestricted->at(3) == "YXBOARD");
        CHECK(unrestricted->back() == "YXNBEST 3");
        CHECK_FALSE(hasLinePrefix(*unrestricted, "YXPLAYSELF"));
        CHECK_FALSE(hasLinePrefix(*unrestricted, "YXOPPDIST"));

        const auto constrained = profile::encodeRequest(profile, wallRequest(stones, 4, 3));
        REQUIRE(constrained);
        auto expected = *unrestricted;
        if (stones == 1) expected.back() = "YXOPPDIST 4";
        if (stones == 2) expected.back() = "YXPLAYSELF 4";
        CHECK(*constrained == expected);
    }
}

TEST_CASE("wkr17_other: the host supplies the distance and empty multi-PV skips BEGIN") {
    const auto profile            = loadRapfiV3Profile();
    auto       request            = emptyBoardRequest(3);
    request.minSecondMoveDistance = 6;
    const auto empty              = profile::encodeRequest(profile, request);
    REQUIRE(empty);
    CHECK(*empty == Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "YXNBEST 3"});
    REQUIRE(request.position.play({7, 7}));
    const auto white = profile::encodeRequest(profile, request);
    REQUIRE(white);
    CHECK(*white == Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "YXBOARD", "7,7,2", "DONE",
                          "YXOPPDIST 6"});
}
