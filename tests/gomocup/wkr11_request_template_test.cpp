#include <doctest.h>

#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "../support/search_requests.hpp"
#include "gomo/core/option_schema.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/engine/manual_scheduler.hpp"
#include "gomo/gomocup/gomocup_encode.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/transport/pump_transport.hpp"

namespace {

using namespace gomo;
using namespace std::chrono_literals;
using Lines = std::vector<std::string>;

/// Records each transport write: a writeLine is a 1-line unit, a writeLines call is one unit.
class UnitTransport final : public Transport {
  public:
    std::expected<void, TransportError> start(TransportListener& listener) override {
        listener_ = &listener;
        return {};
    }
    std::expected<void, TransportError> writeLine(std::string_view line) override {
        std::lock_guard lock(mutex_);
        units_.push_back({std::string{line}});
        flat_.emplace_back(line);
        return {};
    }
    std::expected<void, TransportError> writeLines(
        std::span<const std::string_view> lines) override {
        std::lock_guard lock(mutex_);
        units_.emplace_back(lines.begin(), lines.end());
        for (std::string_view line : lines) flat_.emplace_back(line);
        return {};
    }
    void close() override {
        TransportListener* listener = nullptr;
        {
            std::lock_guard lock(mutex_);
            if (closed_) return;
            closed_  = true;
            listener = listener_;
        }
        if (listener) listener->onClosed(CloseReason::Requested);
    }

    void say(std::string_view line) { listener_->onLine(line); }

    std::vector<Lines> units() {
        std::lock_guard lock(mutex_);
        return units_;
    }
    Lines flat() {
        std::lock_guard lock(mutex_);
        return flat_;
    }
    void clear() {
        std::lock_guard lock(mutex_);
        units_.clear();
        flat_.clear();
    }

  private:
    std::mutex         mutex_;
    TransportListener* listener_{nullptr};
    bool               closed_{false};
    std::vector<Lines> units_;
    Lines              flat_;
};

struct RecordingSink final : EventSink {
    void onEvent(const SearchEvent& event) override { events.push_back(event); }

    std::vector<SearchEvent> events;
};

profile::Profile loadRapfiV3Profile() {
    std::ifstream file(GOMO_WKR07_PROFILE);
    REQUIRE(file.is_open());
    const std::string text{std::istreambuf_iterator<char>{file}, {}};
    profile::Profile  profile;
    const auto        loaded = profile::load("rapfi-v3.ext", text, profile);
    REQUIRE(loaded.errors.empty());
    CHECK(loaded.unknown.empty());
    return profile;
}

Position makeBoard(int w, int h, std::vector<Coord> moves = {}, BoardLayout layout = {}) {
    auto pos = Position::create(w, h, std::move(layout));
    REQUIRE(pos);
    for (Coord c : moves) REQUIRE(pos->play(c));
    return std::move(*pos);
}

Rules caroRules(std::optional<int> maxMoves = std::nullopt) {
    Rules rules;
    rules.board                 = BoardRule::Freestyle;
    rules.opening               = OpeningRule::FreeOpen;
    rules.maxMoves              = maxMoves;
    rules.extensions["variant"] = std::string{"caro"};
    return rules;
}

}  // namespace

TEST_CASE(
    "wkr11_loader: rule-map and request lines load, layer, validate and preserve rule/layout") {
    profile::Profile  profile;
    const std::string text =
        "rule-map board=freestyle value=0\n"
        "rule-map board=freestyle opening=free ext=variant=caro value=8\n"
        "rule-map board=freestyle value=9\n"
        "rule-map\n"
        "rule-map board=bogus value=0\n"
        "rule-map board=freestyle opening=bogus value=0\n"
        "rule-map board=freestyle\n"
        "rule-map board=freestyle ext=badext value=0\n"
        "rule-map board=freestyle ext=a=1,a=2 value=0\n"
        "request when=square line=\"START {width}\"\n"
        "request when=rect line=\"RECTSTART {width},{height}\"\n"
        "request line=\"INFO rule {rule}\"\n"
        "request when=max_moves line=\"INFO max_moves {max_moves}\"\n"
        "request limits=options\n"
        "request each=portal line=\"INFO YXPORTAL {a} {b}\"\n"
        "request when=has_root_exclusions block=\"YXBLOCK\" each=root_exclusion "
        "entry=\"{coord}\" terminator=\"DONE\"\n"
        "request when=has_board_entries block=\"BOARD\" move=\"{coord},{stone}\" "
        "wall=\"{coord},3\" terminator=\"DONE\"\n"
        "request\n"
        "request when=bogus line=\"X\"\n"
        "request line=\"A\" limits=options\n"
        "request limits=bad\n"
        "request line=\"A\" move=\"{coord}\"\n"
        "request line=\"INFO {bogus}\"\n"
        "request line=\"INFO max_moves {max_moves}\"\n"
        "request line=\"UNCLOSED {width\"\n"
        "request block=\"BOARD\" move=\"{coord},{stone}\"\n"
        "request block=\"BOARD\" move=\"{coord},{stone}\" each=wall "
        "entry=\"{coord}\" terminator=\"DONE\"\n"
        "request block=\"YXBLOCK\" each=bogus entry=\"{coord}\" terminator=\"DONE\"\n"
        "rule caro=8\n"
        "layout torus=1\n";
    const auto first = profile::load("req.ext", text, profile);
    CHECK(first.errors.size() == 18);
    REQUIRE(first.unknown.size() == 2);
    CHECK(first.unknown[0].words.front().text == "rule");
    CHECK(first.unknown[1].words.front().text == "layout");
    REQUIRE(profile.request.rules.size() == 2);
    REQUIRE(profile.request.steps.size() == 8);
    CHECK(profile.request.handlesRootExclusions());

    const auto second = profile::load("overlay.ext", "rule-map board=standard value=1\n", profile);
    CHECK(second.errors.empty());
    CHECK(profile.request.rules.size() == 3);

    // Empty template produces an empty RequestEncoder (adapter falls back to built-in encoder).
    profile::Profile empty;
    auto             emptyEncoder = gomocupProfileRequestEncoder(empty);
    REQUIRE(emptyEncoder.has_value());
    CHECK_FALSE(*emptyEncoder);

    // A template referencing {rule} without any rule-map is rejected.
    profile::Profile missingRuleMap;
    REQUIRE(profile::load("bad.ext", "request line=\"INFO rule {rule}\"\n", missingRuleMap)
                .errors.empty());
    CHECK_FALSE(gomocupProfileRequestEncoder(missingRuleMap).has_value());

    // A profile with rule-map entries but no request steps is rejected.
    profile::Profile onlyRuleMap;
    REQUIRE(profile::load("bad2.ext", "rule-map board=freestyle value=0\n", onlyRuleMap)
                .errors.empty());
    CHECK_FALSE(gomocupProfileRequestEncoder(onlyRuleMap).has_value());

    // gomocupProfileBlocks keeps the Gomocup blocks and adds extra DONE-terminated block heads.
    profile::Profile customBlock;
    REQUIRE(profile::load(
                "blk.ext",
                "request block=\"CUSTOMBLOCK\" each=wall entry=\"{coord}\" terminator=\"DONE\"\n",
                customBlock)
                .errors.empty());
    const encode::BlockRule blocks = gomocupProfileBlocks(customBlock);
    CHECK(blocks.terminator == "DONE");
    CHECK(std::ranges::contains(blocks.heads, std::string{"BOARD"}));
    CHECK(std::ranges::contains(blocks.heads, std::string{"YXBLOCK"}));
    CHECK(std::ranges::contains(blocks.heads, std::string{"CUSTOMBLOCK"}));
}

TEST_CASE("wkr11_script: Rapfi V3 profile encodes rect, Caro, walls, portals and torus") {
    const profile::Profile profile = loadRapfiV3Profile();
    auto                   encoder = gomocupProfileRequestEncoder(profile);
    REQUIRE(encoder.has_value());
    REQUIRE(*encoder);

    // Empty square Freestyle board.
    {
        const auto encoded = (*encoder)(test::makeRequest(Rules{}, makeBoard(15, 15)));
        REQUIRE(encoded);
        CHECK(*encoded == Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "BEGIN"});
    }

    // Rectangular 15x10 board with moves and turnTime.
    {
        const auto encoded = (*encoder)(
            test::makeRequest(Rules{}, makeBoard(15, 10, {{7, 4}, {8, 4}}), {.turnTime = 1000ms}));
        REQUIRE(encoded);
        CHECK(*encoded == Lines{"RECTSTART 15,10", "INFO rule 0", "INFO timeout_turn 1000",
                                "YXBLOCKRESET", "BOARD", "7,4,1", "8,4,2", "DONE"});
    }

    // Caro (Rules::extensions["variant"] = "caro") -> INFO rule 8.
    {
        const auto encoded =
            (*encoder)(test::makeRequest(caroRules(), makeBoard(15, 15, {{7, 7}})));
        REQUIRE(encoded);
        CHECK(*encoded ==
              Lines{"START 15", "INFO rule 8", "YXBLOCKRESET", "BOARD", "7,7,2", "DONE"});
    }

    // Standard, Renju, Swap1, Swap2.
    {
        const auto stdEncoded = (*encoder)(test::makeRequest(
            Rules{BoardRule::Standard, OpeningRule::FreeOpen, 180}, makeBoard(15, 15)));
        REQUIRE(stdEncoded);
        CHECK(*stdEncoded ==
              Lines{"START 15", "INFO rule 1", "INFO max_moves 180", "YXBLOCKRESET", "BEGIN"});

        const auto renjuEncoded = (*encoder)(
            test::makeRequest(Rules{BoardRule::Renju, OpeningRule::FreeOpen}, makeBoard(15, 15)));
        REQUIRE(renjuEncoded);
        CHECK(*renjuEncoded == Lines{"START 15", "INFO rule 4", "YXBLOCKRESET", "BEGIN"});

        const auto swap1Encoded = (*encoder)(
            test::makeRequest(Rules{BoardRule::Freestyle, OpeningRule::Swap1}, makeBoard(15, 15)));
        REQUIRE(swap1Encoded);
        CHECK(*swap1Encoded == Lines{"START 15", "INFO rule 5", "YXBLOCKRESET", "BEGIN"});

        const auto swap2Encoded = (*encoder)(
            test::makeRequest(Rules{BoardRule::Freestyle, OpeningRule::Swap2}, makeBoard(15, 15)));
        REQUIRE(swap2Encoded);
        CHECK(*swap2Encoded == Lines{"START 15", "INFO rule 6", "YXBLOCKRESET", "BEGIN"});
    }

    // Walled empty board: must use BOARD with x,y,3 lines (not BEGIN).
    {
        const BoardLayout layout{.blocked = {{0, 0}, {1, 2}}};
        const auto encoded = (*encoder)(test::makeRequest(Rules{}, makeBoard(15, 15, {}, layout)));
        REQUIRE(encoded);
        CHECK(*encoded ==
              Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "BOARD", "0,0,3", "1,2,3", "DONE"});
    }

    // Walled board with stones: carries x,y,3 in the board block.
    {
        const BoardLayout layout{.blocked = {{0, 0}, {14, 3}}};
        const auto        encoded =
            (*encoder)(test::makeRequest(Rules{}, makeBoard(15, 15, {{7, 7}, {8, 7}}, layout)));
        REQUIRE(encoded);
        CHECK(*encoded == Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "BOARD", "7,7,1",
                                "8,7,2", "0,0,3", "14,3,3", "DONE"});
    }

    // Portals.
    {
        const BoardLayout layout{.portals = {{{1, 1}, {13, 13}}, {{2, 3}, {12, 11}}}};
        const auto        encoded =
            (*encoder)(test::makeRequest(Rules{}, makeBoard(15, 15, {{7, 7}}, layout)));
        REQUIRE(encoded);
        CHECK(*encoded == Lines{"START 15", "INFO rule 0", "INFO YXPORTAL 1,1 13,13",
                                "INFO YXPORTAL 2,3 12,11", "YXBLOCKRESET", "BOARD", "7,7,2",
                                "DONE"});
    }

    // Torus.
    {
        const BoardLayout layout{.torus = true};
        const auto        encoded =
            (*encoder)(test::makeRequest(Rules{}, makeBoard(15, 15, {{7, 7}}, layout)));
        REQUIRE(encoded);
        CHECK(*encoded == Lines{"START 15", "INFO rule 0", "INFO TORUS 1", "YXBLOCKRESET", "BOARD",
                                "7,7,2", "DONE"});
    }

    // Combined: Caro + maxMoves + all 4 limits + torus + portals + walls + moves.
    {
        const BoardLayout layout{
            .torus = true, .blocked = {{0, 0}, {14, 3}}, .portals = {{{1, 1}, {13, 13}}}};
        const Limits limits{
            .turnTime = 500ms, .matchTime = 60000ms, .maxDepth = 12, .maxNodes = 50000};
        const auto encoded = (*encoder)(
            test::makeRequest(caroRules(200), makeBoard(15, 15, {{7, 7}, {8, 7}}, layout), limits));
        REQUIRE(encoded);
        CHECK(*encoded == Lines{"START 15", "INFO rule 8", "INFO max_moves 200",
                                "INFO timeout_turn 500", "INFO timeout_match 60000",
                                "INFO max_depth 12", "INFO max_node 50000", "INFO TORUS 1",
                                "INFO YXPORTAL 1,1 13,13", "YXBLOCKRESET", "BOARD", "7,7,1",
                                "8,7,2", "0,0,3", "14,3,3", "DONE"});
    }
}

TEST_CASE(
    "wkr11_script: GomocupEngine sends profile board blocks as one unit and refuses unsupported") {
    const profile::Profile profile = loadRapfiV3Profile();
    auto                   encoder = gomocupProfileRequestEncoder(profile);
    REQUIRE(encoder.has_value());

    UnitTransport transport;
    GomocupEngine engine(transport, {}, *encoder, {}, gomocupProfileBlocks(profile),
                         gomocupProfileCapabilities(profile), profile.options);
    REQUIRE(engine.open());

    const BoardLayout layout{
        .torus = true, .blocked = {{0, 0}, {14, 3}}, .portals = {{{1, 1}, {13, 13}}}};
    REQUIRE(engine.setRules(caroRules()));

    RecordingSink sink;
    REQUIRE(engine.startSearch(makeBoard(15, 15, {{7, 7}, {8, 7}}, layout), {}, sink));
    const auto units = transport.units();
    REQUIRE(units.size() == 6);
    CHECK(units[0] == Lines{"START 15"});
    CHECK(units[1] == Lines{"INFO rule 8"});
    CHECK(units[2] == Lines{"INFO TORUS 1"});
    CHECK(units[3] == Lines{"INFO YXPORTAL 1,1 13,13"});
    CHECK(units[4] == Lines{"YXBLOCKRESET"});
    CHECK(units[5] == Lines{"BOARD", "7,7,1", "8,7,2", "0,0,3", "14,3,3", "DONE"});

    transport.say("6,6");
    CHECK(sink.events == std::vector<SearchEvent>{BestMoveEvent{{6, 6}}});

    // Unmapped rule, unknown extension, extra extension, bad limit and layout extension return
    // Unsupported with nothing written.
    transport.clear();
    const auto checkRefused = [&](const SearchRequest& req) {
        const auto res = (*encoder)(req);
        REQUIRE_FALSE(res);
        CHECK(res.error() == EngineError::Unsupported);
    };
    checkRefused(
        test::makeRequest(Rules{BoardRule::Standard, OpeningRule::Swap1}, makeBoard(15, 15)));
    Rules caroSwap   = caroRules();
    caroSwap.opening = OpeningRule::Swap2;
    checkRefused(test::makeRequest(caroSwap, makeBoard(15, 15)));
    Rules extraExt               = caroRules();
    extraExt.extensions["extra"] = std::int64_t{1};
    checkRefused(test::makeRequest(extraExt, makeBoard(15, 15)));
    checkRefused(
        test::makeRequest(Rules{.extensions = {{"unknown", std::string{"x"}}}}, makeBoard(15, 15)));
    checkRefused(test::makeRequest(Rules{}, makeBoard(15, 15), {.turnTime = -1ms}));
    BoardLayout extLayout;
    extLayout.extensions["custom"] = std::int64_t{1};
    checkRefused(test::makeRequest(Rules{}, makeBoard(15, 15, {}, extLayout)));

    REQUIRE(engine.setRules(Rules{BoardRule::Standard, OpeningRule::Swap2}));
    CHECK(engine.startSearch(makeBoard(15, 15), {}, sink) ==
          std::unexpected(EngineError::Unsupported));
    CHECK(transport.flat().empty());

    // A square-only profile without rect/torus/wall/portal support refuses those requests.
    profile::Profile squareOnly;
    REQUIRE(profile::load("v2.ext", R"(
capabilities rectangular=false
rule-map board=freestyle value=0
request when=square line="START {width}"
request line="INFO rule {rule}"
request when=empty_board line="BEGIN"
request when=has_moves block="BOARD" move="{coord},{stone}" terminator="DONE"
)",
                          squareOnly)
                .errors.empty());
    auto v2Enc = gomocupProfileRequestEncoder(squareOnly);
    REQUIRE(v2Enc.has_value());
    CHECK((*v2Enc)(test::makeRequest(Rules{}, makeBoard(15, 15))) ==
          Lines{"START 15", "INFO rule 0", "BEGIN"});
    CHECK((*v2Enc)(test::makeRequest(Rules{}, makeBoard(15, 10))) ==
          std::unexpected(EngineError::Unsupported));
    CHECK((*v2Enc)(test::makeRequest(Rules{}, makeBoard(15, 15, {}, BoardLayout{.torus = true}))) ==
          std::unexpected(EngineError::Unsupported));
    CHECK((*v2Enc)(test::makeRequest(Rules{},
                                     makeBoard(15, 15, {}, BoardLayout{.blocked = {{0, 0}}}))) ==
          std::unexpected(EngineError::Unsupported));
    CHECK((*v2Enc)(test::makeRequest(
              Rules{}, makeBoard(15, 15, {}, BoardLayout{.portals = {{{1, 1}, {13, 13}}}}))) ==
          std::unexpected(EngineError::Unsupported));
    CHECK((*v2Enc)(test::makeRequest(Rules{}, makeBoard(15, 15), {}, {{3, 3}})) ==
          std::unexpected(EngineError::Unsupported));

    // Escape hatch: a custom RequestEncoder still replaces the script completely.
    UnitTransport  customTransport;
    RecordingSink  customSink;
    RequestEncoder escapeHatch = [](const SearchRequest&) -> EncodedRequest {
        return Lines{"CUSTOM_BEGIN"};
    };
    GomocupEngine customEngine(customTransport, {}, std::move(escapeHatch));
    REQUIRE(customEngine.open());
    REQUIRE(customEngine.startSearch(makeBoard(15, 15), {}, customSink));
    CHECK(customTransport.flat() == Lines{"CUSTOM_BEGIN"});
    customTransport.say("7,7");
}

TEST_CASE("wkr11_root_exclusions: YXBLOCKRESET, YXBLOCK..DONE and empty list writes no YXBLOCK") {
    const profile::Profile profile = loadRapfiV3Profile();
    auto                   encoder = gomocupProfileRequestEncoder(profile);
    REQUIRE(encoder.has_value());

    // Direct encoding: non-empty rootExclusions emits YXBLOCKRESET, YXBLOCK, cells, DONE.
    {
        const auto encoded = (*encoder)(
            test::makeRequest(Rules{}, makeBoard(15, 15, {{7, 7}}), {}, {{3, 3}, {4, 5}}));
        REQUIRE(encoded);
        CHECK(*encoded == Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "YXBLOCK", "3,3", "4,5",
                                "DONE", "BOARD", "7,7,2", "DONE"});
    }

    // Direct encoding: empty rootExclusions emits YXBLOCKRESET and no YXBLOCK.
    {
        const auto encoded =
            (*encoder)(test::makeRequest(Rules{}, makeBoard(15, 15, {{7, 7}}), {}, {}));
        REQUIRE(encoded);
        CHECK(*encoded ==
              Lines{"START 15", "INFO rule 0", "YXBLOCKRESET", "BOARD", "7,7,2", "DONE"});
    }

    // Off-board exclusion is rejected before anything is emitted.
    {
        const auto bad =
            (*encoder)(test::makeRequest(Rules{}, makeBoard(15, 15), {}, {{3, 3}, {15, 0}}));
        CHECK(bad == std::unexpected(EngineError::Unsupported));
    }

    // Default encoder without a profile template refuses non-empty rootExclusions.
    CHECK(encode::defaultGomocupRequest(
              test::makeRequest(Rules{}, makeBoard(15, 15), {}, {{3, 3}})) ==
          std::unexpected(EngineError::Unsupported));
}

TEST_CASE(
    "wkr11_root_exclusions: setOption full-replace through GomocupEngine and DeadlineEngine") {
    const profile::Profile profile = loadRapfiV3Profile();
    auto                   encoder = gomocupProfileRequestEncoder(profile);
    REQUIRE(encoder.has_value());

    // Default GomocupEngine without an encoder refuses rootExclusions.
    {
        UnitTransport transport;
        GomocupEngine plain(transport);
        REQUIRE(plain.open());
        CHECK(plain.setOption(kRootExclusionsOption, std::vector<Coord>{{3, 3}}) ==
              std::unexpected(EngineError::Unsupported));
    }

    profile::Profile withFatal = profile;
    REQUIRE(profile::load("fatal.ext", "fatal regex=\"^ERROR Unknown command\"\n", withFatal)
                .errors.empty());
    auto fatalMatcher = gomocupProfileFatalErrors(withFatal);
    REQUIRE(fatalMatcher.has_value());

    UnitTransport   transport;
    GomocupEngine   engine(transport, {}, *encoder, {}, gomocupProfileBlocks(profile),
                           gomocupProfileCapabilities(profile), profile.options, *fatalMatcher);
    ManualScheduler scheduler;
    DeadlineEngine  deadline(engine, {.grace = 500ms}, scheduler);
    EnginePort&     port = deadline;

    // NotReady before open().
    CHECK(port.setOption(kRootExclusionsOption, std::vector<Coord>{{3, 3}}) ==
          std::unexpected(EngineError::NotReady));
    REQUIRE(engine.open());

    // Wrong Value type or negative coord returns Unsupported.
    CHECK(port.setOption(kRootExclusionsOption, std::int64_t{3}) ==
          std::unexpected(EngineError::Unsupported));
    CHECK(port.setOption(kRootExclusionsOption, std::vector<Coord>{{-1, 2}}) ==
          std::unexpected(EngineError::Unsupported));

    // Set exclusions and run search: YXBLOCK..DONE is written as one atomic unit.
    REQUIRE(port.setOption(kRootExclusionsOption, std::vector<Coord>{{3, 3}, {4, 5}}));
    CHECK(transport.flat().empty());

    const Position board = makeBoard(15, 15, {{7, 7}});
    RecordingSink  sink1;
    REQUIRE(port.startSearch(board, {}, sink1));
    CHECK(transport.units() == std::vector<Lines>{{"START 15"},
                                                  {"INFO rule 0"},
                                                  {"YXBLOCKRESET"},
                                                  {"YXBLOCK", "3,3", "4,5", "DONE"},
                                                  {"BOARD", "7,7,2", "DONE"}});

    // Busy while searching.
    CHECK(port.setOption(kRootExclusionsOption, std::vector<Coord>{}) ==
          std::unexpected(EngineError::Busy));
    transport.say("6,6");
    CHECK(sink1.events == std::vector<SearchEvent>{BestMoveEvent{{6, 6}}});

    // Retry re-sends YXBLOCKRESET and the full exclusion list.
    transport.clear();
    RecordingSink sink2;
    REQUIRE(port.startSearch(board, {}, sink2));
    CHECK(transport.units() == std::vector<Lines>{{"START 15"},
                                                  {"INFO rule 0"},
                                                  {"YXBLOCKRESET"},
                                                  {"YXBLOCK", "3,3", "4,5", "DONE"},
                                                  {"BOARD", "7,7,2", "DONE"}});
    transport.say("6,7");

    // Full replace with a different list.
    transport.clear();
    REQUIRE(port.setOption(kRootExclusionsOption, std::vector<Coord>{{9, 9}}));
    RecordingSink sink3;
    REQUIRE(port.startSearch(board, {}, sink3));
    CHECK(transport.units() == std::vector<Lines>{{"START 15"},
                                                  {"INFO rule 0"},
                                                  {"YXBLOCKRESET"},
                                                  {"YXBLOCK", "9,9", "DONE"},
                                                  {"BOARD", "7,7,2", "DONE"}});
    transport.say("6,8");

    // Empty list clears exclusions: YXBLOCKRESET only, no YXBLOCK.
    transport.clear();
    REQUIRE(port.setOption(kRootExclusionsOption, std::vector<Coord>{}));
    RecordingSink sink4;
    REQUIRE(port.startSearch(board, {}, sink4));
    CHECK(transport.units() ==
          std::vector<Lines>{
              {"START 15"}, {"INFO rule 0"}, {"YXBLOCKRESET"}, {"BOARD", "7,7,2", "DONE"}});
    transport.say("6,9");

    // Off-board exclusion on a smaller board is refused at startSearch with nothing sent.
    transport.clear();
    REQUIRE(port.setOption(kRootExclusionsOption, std::vector<Coord>{{12, 12}}));
    RecordingSink sinkBad;
    CHECK(port.startSearch(makeBoard(10, 10), {}, sinkBad) ==
          std::unexpected(EngineError::Unsupported));
    CHECK(transport.flat().empty());

    // Desynced and Closed return NotReady.
    transport.say("ERROR Unknown command: 3");
    CHECK(port.state() == EngineState::Desynced);
    CHECK(port.setOption(kRootExclusionsOption, std::vector<Coord>{}) ==
          std::unexpected(EngineError::NotReady));
    transport.close();
    CHECK(port.setOption(kRootExclusionsOption, std::vector<Coord>{}) ==
          std::unexpected(EngineError::NotReady));
}
