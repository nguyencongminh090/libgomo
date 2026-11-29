// EP-04: the library's Gomocup profile parser and terminal-shape check against gomo-cli's
// extensionLineParser and checkGomocupParseRules, on the same rule files and engine lines.
#include <doctest.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/profile/loader.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"
#include "wiring/gomocup_protocol.hpp"

namespace cli     = gomo::cli;
namespace old     = gomo::cli::legacy_ext;
namespace profile = gomo::profile;

namespace {

constexpr std::string_view kRules =
    "parse realtime regex=\"^MESSAGE REALTIME (\\w+) (\\d+),(\\d+)\" "
    "fields=kind:string,x:int,y:int\n"
    "parse threads regex=\"^MESSAGE INFO MAX_THREAD_NUM (\\d+)$\" fields=n:int\n"
    "parse moves regex=\"^\\d+,\\d+$\"\n"
    "parse any regex=\"ERROR\"\n"
    "parse swap regex=\"^SW\"\n"
    "parse about2 regex=\"^name=\"\n"
    "parse typed regex=\"^T (\\S+) (\\S+) (\\S+)(?: (\\S+))?$\" "
    "fields=c:coord,b:bool,d:double,o:string\n"
    "parse num regex=\"^N(?: (\\d+))?$\" fields=n:int\n"
    "parse fall regex=\"^N\"\n"
    "parse all regex=\".\"\n";

const std::vector<std::string> kLines{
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
    R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")",
    R"(name="fake", version="1")",
    R"(name="a",version="b")",
    "12,3 is not a move",
    "",
    "  ",
    "T 3,4 yes 1.5",
    "T 3,4 off 2 word",
    "T 3,4 maybe 2",
    "T d4 yes 2",
    "N",
    "N 42",
    "N x",
    "MESSAGE Transposition table full: 12.5%",
    "FORBID 07070808.",
    "MESSAGE VCN Mode enabled: VCF",
};

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE_MESSAGE(in, path);
    return std::string{std::istreambuf_iterator<char>{in}, {}};
}

std::vector<std::string> allLines() {
    std::vector<std::string> lines = kLines;
    for (const char* name : {"rapfi-brief-default.txt", "rapfi-nbest-normal.txt",
                             "rapfi-normal-partial.txt", "rapfi-ucilike-partial.txt"}) {
        std::ifstream fixture(std::string{GOMO_FIXTURE_DIR} + "/" + name, std::ios::binary);
        REQUIRE_MESSAGE(fixture.is_open(), name);
        for (std::string line; std::getline(fixture, line);) {
            if (line.ends_with('\r')) line.pop_back();
            lines.push_back(line);
        }
    }
    return lines;
}

struct Both {
    old::Extensions  ext;
    profile::Profile prof;
};

Both loadBoth(std::string_view text) {
    Both both;
    REQUIRE(old::parseExtensionFile("t.ext", text, both.ext).empty());
    REQUIRE(profile::load("t.ext", text, both.prof).errors.empty());
    return both;
}

// Same events from gomo-cli's parser and the library's, alone and chained before the built-ins.
void compareParsers(const Both& both, const std::vector<std::string>& lines) {
    const auto cliExt = old::extensionLineParser(both.ext.parseRules);
    auto       libExt = gomo::gomocupProfileParser(both.prof, cli::parseAboutLine);
    REQUIRE(libExt.has_value());
    const auto cliParser = cli::gomocupLineParser(cliExt);
    const auto libParser = cli::gomocupLineParser(*libExt);
    for (const auto& line : lines) {
        CHECK_MESSAGE(cliExt(line) == (*libExt)(line), line);
        CHECK_MESSAGE(cliParser(line) == libParser(line), line);
    }
}

std::vector<std::string> sources() {
    const std::string examples =
        std::string{GOMO_FIXTURE_DIR} + "/../../../apps/gomo-cli/examples/rapfi.ext";
    return {std::string{kRules}, readFile(examples)};
}

}  // namespace

TEST_CASE("ep04_oracle both parsers give the same events on every rule file and line") {
    const auto lines = allLines();
    for (const auto& text : sources()) {
        const auto both = loadBoth(text);
        REQUIRE(both.ext.parseRules.size() == both.prof.shapes.size());
        compareParsers(both, lines);
    }
}

TEST_CASE("ep04_oracle both checks drop the same rules with the same messages") {
    const auto lines = allLines();
    for (const auto& text : sources()) {
        auto       both      = loadBoth(text);
        const auto cliErrors = old::checkGomocupParseRules(both.ext.parseRules);
        const auto libErrors = gomo::dropGomocupTerminalShapes(both.prof);
        REQUIRE(cliErrors.size() == libErrors.size());
        for (std::size_t i = 0; i < cliErrors.size(); ++i) {
            CHECK(cliErrors[i].message() == libErrors[i].message());
        }
        std::vector<std::string> cliKept;
        std::vector<std::string> libKept;
        for (const auto& rule : both.ext.parseRules) cliKept.push_back(rule.tag);
        for (const auto& shape : both.prof.shapes) libKept.push_back(shape.name);
        CHECK(cliKept == libKept);
        compareParsers(both, lines);
    }
    // The pinned rule set drops moves, any, swap, about2 and all.
    auto both = loadBoth(kRules);
    CHECK(gomo::dropGomocupTerminalShapes(both.prof).size() == 5);
}

TEST_CASE("ep04_oracle gomo-cli's terminal samples are the library's list") {
    const auto cliSamples = old::gomocupTerminalSamples();
    const auto libSamples = gomo::gomocupTerminalSamples();
    CHECK(cliSamples.data() == libSamples.data());
    CHECK(cliSamples.size() == libSamples.size());
}
