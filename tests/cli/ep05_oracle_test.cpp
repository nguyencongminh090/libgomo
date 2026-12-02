// EP-05: the library's encode::profileCommand and encode::gomocupSetupLines against the frozen
// pre-EP-06 GomocupProtocol::extension and gomocupSetupLines (tests/cli/legacy), on the same
// command files and requests.
#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "../support/search_requests.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/profile/loader.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"
#include "wiring/gomocup_protocol.hpp"
#include "wiring/gtp_protocol.hpp"
#include "wiring/katagomo_protocol.hpp"

namespace cli     = gomo::cli;
namespace old     = gomo::cli::legacy_ext;
namespace profile = gomo::profile;
using gomo::Coord;
using gomo::EngineError;
using gomo::Value;

namespace {

constexpr std::string_view kCommands =
    "command plain name=YXPLAIN\n"
    "command thread name=\"INFO VCTHREAD\" args=int\n"
    "command mix name=X args=int,double,bool,string,coord,coords\n"
    "command vcf name=YXVCF block=position terminator=DONE until=none\n"
    "command pos name=ECHO setup=position block=position terminator=DONE until=terminal\n"
    "command setup name=YXVCN args=int setup=position until=terminal|error\n"
    "command term name=YXT terminator=END until=token:END\n";

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE_MESSAGE(in, path);
    return std::string{std::istreambuf_iterator<char>{in}, {}};
}

std::vector<std::string> sources() {
    const std::string examples =
        std::string{GOMO_FIXTURE_DIR} + "/../../../apps/gomo-cli/examples/rapfi.ext";
    return {std::string{kCommands}, readFile(examples)};
}

// One valid argument per type, as gomo-cli's commandArgs would give it.
std::vector<Value> argsFor(const profile::CommandDef& def) {
    std::vector<Value> args;
    for (profile::ArgType t : def.args) {
        switch (t) {
        case profile::ArgType::Int: args.emplace_back(std::int64_t{2}); break;
        case profile::ArgType::Double: args.emplace_back(1.5); break;
        case profile::ArgType::Bool: args.emplace_back(true); break;
        case profile::ArgType::String: args.emplace_back(std::string{"two words"}); break;
        case profile::ArgType::Coord: args.emplace_back(Coord{3, 4}); break;
        case profile::ArgType::Coords: args.emplace_back(std::vector<Coord>{{1, 2}, {5, 6}}); break;
        case profile::ArgType::Score: FAIL("score is an output field type"); break;
        }
    }
    return args;
}

gomo::Position position(int width, int height, gomo::BoardLayout layout, bool moves) {
    auto p = gomo::Position::create(width, height, std::move(layout));
    REQUIRE(p);
    if (moves) {
        REQUIRE(p->play({7, 7}));
        REQUIRE(p->play({8, 7}));
        REQUIRE(p->play({7, 8}));
    }
    return *p;
}

std::vector<gomo::SearchRequest> requests() {
    gomo::BoardLayout walls;
    walls.blocked          = {Coord{0, 0}, Coord{9, 9}};
    gomo::BoardLayout full = walls;
    full.torus             = true;
    full.portals           = {{Coord{1, 1}, Coord{12, 9}}};
    full.extensions.emplace("caro_gap", std::int64_t{2});

    gomo::Rules plain;
    gomo::Rules extended;
    extended.extensions.emplace("caro", true);
    extended.maxMoves = 100;
    gomo::Rules noId;
    noId.board   = gomo::BoardRule::Renju;
    noId.opening = gomo::OpeningRule::Swap2;
    gomo::Limits limits;
    limits.turnTime  = std::chrono::milliseconds{5000};
    limits.matchTime = std::chrono::milliseconds{60000};
    limits.maxDepth  = 12;
    limits.maxNodes  = 100000;

    std::vector<gomo::SearchRequest> out;
    for (const auto& [w, h] : {std::pair{15, 15}, std::pair{15, 10}}) {
        for (bool moves : {false, true}) {
            for (const auto& layout : {gomo::BoardLayout{}, walls, full}) {
                for (const auto& rules : {plain, extended, noId}) {
                    out.push_back(
                        gomo::test::makeRequest(rules, position(w, h, layout, moves), limits));
                }
            }
        }
    }
    return out;
}

}  // namespace

TEST_CASE("ep05_oracle both builders put the same lines on the wire or both refuse") {
    const auto reqs = requests();
    for (const std::string& text : sources()) {
        old::Extensions ext;
        REQUIRE(old::parseExtensionFile("t.ext", text, ext).empty());
        profile::Profile prof;
        REQUIRE(profile::load("t.ext", text, prof).errors.empty());
        REQUIRE(prof.commands.size() == ext.commands.size());
        for (const old::ExtCommandDef& cliDef : ext.commands) {
            const profile::CommandDef* def = prof.find(cliDef.name);
            REQUIRE_MESSAGE(def, cliDef.name);
            const auto args = argsFor(*def);
            for (const auto& req : reqs) {
                CAPTURE(cliDef.name);
                CAPTURE(req.position.width());
                CAPTURE(req.position.moves().size());
                CAPTURE(req.position.layout().blocked.size());
                CAPTURE(req.rules.extensions.size());
                const auto a = old::gomocupExtension(cliDef, args, req);
                const auto b = gomo::encode::profileCommand(*def, args, req);
                REQUIRE(a.has_value() == b.has_value());
                if (a) {
                    CHECK(gomo::commandLines(*b) == gomo::commandLines(*a));
                } else {
                    CHECK(b.error() == a.error());
                }
            }
        }
    }
}

TEST_CASE("ep05_oracle gomo-cli's setup lines equal the library's") {
    for (const auto& req : requests()) {
        const auto a = old::gomocupSetupLines(req);
        const auto b = gomo::encode::gomocupSetupLines(req);
        REQUIRE(a.has_value() == b.has_value());
        if (a) {
            CHECK(*b == *a);
        } else {
            CHECK(b.error() == a.error());
        }
    }
}

TEST_CASE("ep05_oracle gomo-cli's GTP and KataGomo protocols refuse a profile command") {
    old::Extensions ext;
    REQUIRE(old::parseExtensionFile("t.ext", kCommands, ext).empty());
    const cli::GtpProtocol      gtp;
    const cli::KataGomoProtocol kata;
    const auto                  req = gomo::test::makeRequest({}, position(15, 15, {}, true), {});
    for (const old::ExtCommandDef& def : ext.commands) {
        CAPTURE(def.name);
        CHECK(gtp.extension(old::toProfile(def), {}, req).error() == EngineError::Unsupported);
        CHECK(kata.extension(old::toProfile(def), {}, req).error() == EngineError::Unsupported);
    }
}
