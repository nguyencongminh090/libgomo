#include <doctest.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "../support/search_requests.hpp"
#include "gomo/c/gomo.h"
#include "gomo/json/json.hpp"

#ifdef GOMO_FAKE_GOMOCUP
#include "gomo/process/process_transport.hpp"
#endif

namespace {

using namespace gomo;
using namespace gomo::json;

struct EngineGuard {
    gomo_engine* handle{nullptr};
    explicit EngineGuard(gomo_engine* h) noexcept : handle(h) {}
    ~EngineGuard() { gomo_destroy(handle); }
    EngineGuard(const EngineGuard&)            = delete;
    EngineGuard& operator=(const EngineGuard&) = delete;
                 operator gomo_engine*() const noexcept { return handle; }
};

ApiResult parseResult(const char* raw) {
    REQUIRE(raw != nullptr);
    const auto parsed = readApiResult(raw);
    REQUIRE_MESSAGE(parsed.has_value(), raw);
    return *parsed;
}

SearchEvent parseEvent(const char* raw) {
    REQUIRE(raw != nullptr);
    const auto parsed = readSearchEvent(raw);
    REQUIRE_MESSAGE(parsed.has_value(), raw);
    return *parsed;
}

std::string readState(gomo_engine* h) {
    const char* raw = gomo_state(h);
    REQUIRE(raw != nullptr);
    const auto doc = parse(raw);
    REQUIRE(doc.has_value());
    const auto* st = doc->find("state");
    REQUIRE(st != nullptr);
    const auto sv = st->asString();
    REQUIRE(sv.has_value());
    return std::string{*sv};
}

std::string readFileText(const char* path) {
    std::ifstream file(path);
    REQUIRE(file.is_open());
    return std::string{std::istreambuf_iterator<char>{file}, {}};
}

std::vector<std::string> drainCommands(gomo_engine* h) {
    std::vector<std::string> out;
    while (const char* cmd = gomo_poll_command(h)) out.emplace_back(cmd);
    return out;
}

std::vector<std::string> drainEvents(gomo_engine* h) {
    std::vector<std::string> out;
    while (const char* ev = gomo_poll(h)) out.emplace_back(ev);
    return out;
}

const char* kEmpty15x15 = R"({"schemaVersion":1,"width":15,"height":15,"moves":[]})";

}  // namespace

TEST_CASE("wkr13_drive: push sink and writer with Rapfi V3 profile") {
    const std::string profileText = readFileText(GOMO_WKR13_PROFILE);
    EngineGuard       engine{gomo_create(profileText.c_str())};
    REQUIRE(engine.handle != nullptr);
    CHECK(gomo_last_error() == nullptr);
    CHECK(gomo_schema_version() == kSchemaVersion);
    CHECK(readState(engine) == "ready");

    std::vector<std::string> writtenUnits;
    auto                     writeCb = [](const char* unit, void* ud) -> int {
        auto* list = static_cast<std::vector<std::string>*>(ud);
        list->emplace_back(unit);
        return 0;
    };
    CHECK(parseResult(gomo_set_writer(engine, writeCb, &writtenUnits)).ok);

    std::vector<std::string> eventJsons;
    auto                     sinkCb = [](const char* eventJson, void* ud) {
        auto* list = static_cast<std::vector<std::string>*>(ud);
        list->emplace_back(eventJson);
    };
    CHECK(parseResult(gomo_set_sink(engine, sinkCb, &eventJsons)).ok);

    const char* caroRules = R"({"schemaVersion":1,"board":"freestyle","opening":"free",)"
                            R"("extensions":{"variant":"caro"}})";
    CHECK(parseResult(gomo_set_rules(engine, caroRules)).ok);

    const char* opts =
        R"({"schemaVersion":1,"options":{"showDetail":2,"rootExclusions":[{"x":3,"y":3}]}})";
    CHECK(parseResult(gomo_set_options(engine, opts)).ok);
    REQUIRE(writtenUnits == std::vector<std::string>{"INFO SHOW_DETAIL 2"});
    writtenUnits.clear();

    const char* posJson = R"({
        "schemaVersion": 1,
        "width": 15,
        "height": 10,
        "layout": {
            "torus": true,
            "blocked": [{"x": 0, "y": 0}],
            "portals": [[{"x": 1, "y": 1}, {"x": 2, "y": 2}]]
        },
        "moves": [
            {"x": 7, "y": 5, "side": "black"},
            {"x": 7, "y": 6, "side": "white"}
        ]
    })";
    const char* limJson = R"({"schemaVersion":1,"turnTimeMs":2000,"maxDepth":12})";
    CHECK(parseResult(gomo_start_search(engine, posJson, limJson)).ok);
    CHECK(readState(engine) == "busy");

    const std::vector<std::string> expectedUnits{
        "RECTSTART 15,10",   "INFO rule 8",        "INFO timeout_turn 2000",
        "INFO max_depth 12", "INFO TORUS 1",       "INFO YXPORTAL 1,1 2,2",
        "YXBLOCKRESET",      "YXBLOCK\n3,3\nDONE", "BOARD\n7,5,1\n7,6,2\n0,0,3\nDONE",
    };
    CHECK(writtenUnits == expectedUnits);
    CHECK(eventJsons.empty());

    // Feed Rapfi V3 detail block and best move; events must be pushed on feed_line's stack.
    for (const char* line : {
             "OK",
             "INFO PV 0",
             "INFO NUMPV 1",
             "INFO DEPTH 12",
             "INFO NODES 4200",
             "INFO TOTALNODES 9000",
             "INFO TOTALTIME 150",
             "INFO EVAL 150",
             "INFO WINRATE 0.62",
             "INFO BESTLINE 8,5 6,5",
             "INFO PV DONE",
         }) {
        CHECK(parseResult(gomo_feed_line(engine, line)).ok);
    }
    REQUIRE(eventJsons.size() == 2);
    CHECK(std::holds_alternative<UnparsedEvent>(parseEvent(eventJsons[0].c_str())));
    const auto infoDoc = parse(eventJsons[1]);
    REQUIRE(infoDoc.has_value());
    CHECK(infoDoc->find("schemaVersion")->asInt() == 1);
    CHECK(infoDoc->find("sideToMove")->asString() == "black");
    CHECK(infoDoc->find("pvCount")->asInt() == 1);
    const auto* bv = infoDoc->find("blackView");
    REQUIRE(bv != nullptr);
    CHECK(bv->find("score")->find("value")->asInt() == 150);

    const auto infoEv = parseEvent(eventJsons[1].c_str());
    REQUIRE(std::holds_alternative<InfoEvent>(infoEv));
    const auto& info = std::get<InfoEvent>(infoEv);
    CHECK(info.depth == 12);
    CHECK(info.nodes == 9000);
    CHECK(info.sideToMove == Side::Black);
    REQUIRE(info.candidates.size() == 1);
    CHECK(info.candidates[0].rank == 1);
    CHECK(info.candidates[0].move == Coord{8, 5});

    CHECK(parseResult(gomo_feed_line(engine, "8,5\r")).ok);
    CHECK(readState(engine) == "ready");
    REQUIRE(eventJsons.size() == 3);
    const auto bestEv = parseEvent(eventJsons[2].c_str());
    REQUIRE(std::holds_alternative<BestMoveEvent>(bestEv));
    CHECK(std::get<BestMoveEvent>(bestEv).coord == Coord{8, 5});
    CHECK(gomo_poll(engine) == nullptr);
}

TEST_CASE("wkr13_drive: white-to-move blackView score and winrate conversion") {
    const char* profile = "winrate perspective=side-to-move scale=1\n"
                          "frame pv open=\"^INFO PV 0$\" body=\"^INFO \" close=\"^INFO PV DONE$\"\n"
                          "field eval regex=\"^INFO EVAL (\\S+)$\" type=score\n"
                          "field rate regex=\"^INFO WINRATE (\\S+)$\" type=double\n"
                          "map pv info score=eval candidate.score=eval candidate.winrate=rate\n";
    EngineGuard engine{gomo_create(profile)};
    REQUIRE(engine.handle != nullptr);

    // One Black move on board -> White to move.
    const char* whitePos = R"({"width":15,"height":15,"moves":[{"x":7,"y":7,"side":"black"}]})";
    CHECK(parseResult(gomo_start_search(engine, whitePos, "{}")).ok);
    for (const char* line : {"INFO PV 0", "INFO EVAL 120", "INFO WINRATE 0.75", "INFO PV DONE"}) {
        CHECK(parseResult(gomo_feed_line(engine, line)).ok);
    }
    const char* evRaw = gomo_poll(engine);
    REQUIRE(evRaw != nullptr);
    const auto doc = parse(evRaw);
    REQUIRE(doc.has_value());
    CHECK(doc->find("sideToMove")->asString() == "white");
    CHECK(doc->find("blackView")->find("score")->find("value")->asInt() == -120);
    const auto* cands = doc->find("candidates")->asArray();
    REQUIRE(cands != nullptr);
    REQUIRE(cands->size() == 1);
    const auto* cbv = (*cands)[0].find("blackView");
    REQUIRE(cbv != nullptr);
    CHECK(cbv->find("score")->find("value")->asInt() == -120);
    CHECK(cbv->find("winrate")->asDouble() == doctest::Approx(0.25));
}

TEST_CASE("wkr13_drive: pull mode, engine info, capabilities and string lifetime") {
    EngineGuard h1{gomo_create(nullptr)};
    EngineGuard h2{gomo_create("capabilities can_stop=false blocks_host=true max_multi_pv=4\n")};
    REQUIRE(h1.handle != nullptr);
    REQUIRE(h2.handle != nullptr);

    // String returned by h1 stays valid across calls on h2 until the next call on h1 or gomo_free.
    const char* caps1Ptr = gomo_capabilities(h1);
    REQUIRE(caps1Ptr != nullptr);
    const std::string caps1Snapshot{caps1Ptr};

    const char* caps2Ptr = gomo_capabilities(h2);
    REQUIRE(caps2Ptr != nullptr);
    const auto caps2 = readCapabilities(caps2Ptr);
    REQUIRE(caps2.has_value());
    CHECK_FALSE(caps2->canStop);
    CHECK(caps2->blocksHost);
    CHECK_FALSE(caps2->enforceableDeadline);
    CHECK(caps2->maxMultiPv == 4);

    // caps1Ptr must still equal its original contents after calls on h2.
    CHECK(std::string_view{caps1Ptr} == caps1Snapshot);
    const auto caps1 = readCapabilities(caps1Ptr);
    REQUIRE(caps1.has_value());
    CHECK(caps1->canStop);
    CHECK(caps1->enforceableDeadline);
    gomo_free(caps1Ptr);
    gomo_free(caps2Ptr);

    // EngineInfo learned via ABOUT.
    CHECK(gomo_engine_info(h1) == nullptr);
    CHECK(parseResult(gomo_send_raw(h1, "ABOUT")).ok);
    CHECK(drainCommands(h1) == std::vector<std::string>{"ABOUT"});
    CHECK(parseResult(gomo_feed_line(h1, "name=\"Fake\", version=\"1.2\", author=\"Team\"")).ok);
    const char* infoRaw = gomo_engine_info(h1);
    REQUIRE(infoRaw != nullptr);
    const auto info = readEngineInfo(infoRaw);
    REQUIRE(info.has_value());
    CHECK(info->name == "Fake");
    CHECK(info->version == "1.2");
    CHECK(info->author == "Team");

    // Pull-mode search (no writer callback, no sink callback).
    CHECK(parseResult(gomo_start_search(h1, kEmpty15x15, "{}")).ok);
    CHECK(drainCommands(h1) == std::vector<std::string>{"START 15", "INFO rule 0", "BEGIN"});
    CHECK(gomo_poll_command(h1) == nullptr);
    CHECK(gomo_poll(h1) == nullptr);

    CHECK(parseResult(gomo_feed_line(h1, "MESSAGE depth 5 ev 42 n 100 tm 10 pv 7,7 7,8")).ok);
    CHECK(parseResult(gomo_feed_line(h1, "7,7")).ok);
    const auto events = drainEvents(h1);
    REQUIRE(events.size() == 2);
    CHECK(std::holds_alternative<InfoEvent>(parseEvent(events[0].c_str())));
    const auto moveEv = parseEvent(events[1].c_str());
    REQUIRE(std::holds_alternative<BestMoveEvent>(moveEv));
    CHECK(std::get<BestMoveEvent>(moveEv).coord == Coord{7, 7});
    CHECK(gomo_poll(h1) == nullptr);
}

TEST_CASE("wkr13_drive: stop, unsupported stop, and gomo_tick deadline") {
    EngineGuard canStopEngine{gomo_create(nullptr)};
    EngineGuard noStopEngine{gomo_create("capabilities can_stop=false blocks_host=true\n")};
    REQUIRE(canStopEngine.handle != nullptr);
    REQUIRE(noStopEngine.handle != nullptr);

    // Non-zero monotonic clock origin.
    CHECK(parseResult(gomo_tick(canStopEngine, 10000)).ok);
    CHECK(parseResult(gomo_start_search(canStopEngine, kEmpty15x15, R"({"turnTimeMs":1000})")).ok);
    CHECK_FALSE(drainCommands(canStopEngine).empty());

    // Stop before deadline sends YXSTOP and reports result "sent".
    const char* stopRaw = gomo_stop(canStopEngine);
    const auto  stopRes = parseResult(stopRaw);
    CHECK(stopRes.ok);
    CHECK(parse(stopRaw)->find("result")->asString() == "sent");
    CHECK(drainCommands(canStopEngine) == std::vector<std::string>{"YXSTOP"});

    // Finish search with best move.
    CHECK(parseResult(gomo_feed_line(canStopEngine, "7,7")).ok);
    const auto firstEvents = drainEvents(canStopEngine);
    REQUIRE(firstEvents.size() == 1);
    CHECK(std::holds_alternative<BestMoveEvent>(parseEvent(firstEvents[0].c_str())));

    // Second search: let deadline fire via gomo_tick (1000ms turn + 2000ms grace = 13000ms,
    // timeout error after another 2000ms grace = 15000ms).
    CHECK(parseResult(gomo_start_search(canStopEngine, kEmpty15x15, R"({"turnTimeMs":1000})")).ok);
    (void)drainCommands(canStopEngine);

    CHECK(parseResult(gomo_tick(canStopEngine, 12999)).ok);
    CHECK(drainCommands(canStopEngine).empty());
    CHECK(gomo_poll(canStopEngine) == nullptr);

    CHECK(parseResult(gomo_tick(canStopEngine, 13000)).ok);
    CHECK(drainCommands(canStopEngine) == std::vector<std::string>{"YXSTOP"});
    CHECK(gomo_poll(canStopEngine) == nullptr);

    // Backwards timestamp does not regress the clock.
    CHECK(parseResult(gomo_tick(canStopEngine, 5000)).ok);
    CHECK(gomo_poll(canStopEngine) == nullptr);

    CHECK(parseResult(gomo_tick(canStopEngine, 15000)).ok);
    const char* errRaw = gomo_poll(canStopEngine);
    REQUIRE(errRaw != nullptr);
    const auto errEv = parseEvent(errRaw);
    REQUIRE(std::holds_alternative<ErrorEvent>(errEv));
    CHECK(std::get<ErrorEvent>(errEv).message == "engine did not answer");

    // Engine with can_stop=false refuses stop without sending YXSTOP.
    CHECK(parseResult(gomo_start_search(noStopEngine, kEmpty15x15, "{}")).ok);
    (void)drainCommands(noStopEngine);
    const char* noStopRaw = gomo_stop(noStopEngine);
    const auto  noStopRes = parseResult(noStopRaw);
    CHECK_FALSE(noStopRes.ok);
    CHECK(toString(noStopRes.code) == "unsupported");
    CHECK(parse(noStopRaw)->find("result")->asString() == "unsupported");
    CHECK(drainCommands(noStopEngine).empty());
}

TEST_CASE("wkr13_drive: synchronous writer and re-entrant sink startSearch") {
    EngineGuard engine{gomo_create(nullptr)};
    REQUIRE(engine.handle != nullptr);

    struct ReentrantCtx {
        gomo_engine* engine{nullptr};
        int          remaining{1};
        int          bestMoves{0};
        bool         refused{false};
    } ctx{engine.handle, 1, 0, false};

    // Synchronous fake answers directly inside write_cb via gomo_feed_line (pump contract).
    auto syncWrite = [](const char* unit, void* ud) -> int {
        auto* c = static_cast<ReentrantCtx*>(ud);
        if (std::string_view{unit} == "START 15") gomo_feed_line(c->engine, "OK");
        if (std::string_view{unit} == "BEGIN") gomo_feed_line(c->engine, "7,7");
        return 0;
    };
    auto reentrantSink = [](const char* eventJson, void* ud) {
        auto*      c  = static_cast<ReentrantCtx*>(ud);
        const auto ev = readSearchEvent(eventJson);
        if (!ev || !std::holds_alternative<BestMoveEvent>(*ev)) return;
        ++c->bestMoves;
        if (c->remaining-- > 0) {
            const auto res = readApiResult(gomo_start_search(c->engine, kEmpty15x15, "{}"));
            if (!res || !res->ok) c->refused = true;
        }
    };

    CHECK(parseResult(gomo_set_writer(engine, syncWrite, &ctx)).ok);
    CHECK(parseResult(gomo_set_sink(engine, reentrantSink, &ctx)).ok);
    CHECK(parseResult(gomo_start_search(engine, kEmpty15x15, "{}")).ok);
    CHECK_FALSE(ctx.refused);
    CHECK(ctx.bestMoves == 2);
    CHECK(readState(engine) == "ready");
}

#ifdef GOMO_FAKE_GOMOCUP
TEST_CASE("wkr13_drive: real fake_gomocup process driven through C API") {
    struct ProcBridge final : TransportListener {
        std::mutex               mutex;
        std::condition_variable  cv;
        std::vector<std::string> lines;
        bool                     closed{false};

        void onLine(std::string_view line) override {
            {
                std::lock_guard lock(mutex);
                lines.emplace_back(line);
            }
            cv.notify_one();
        }
        void onClosed(CloseReason) override {
            {
                std::lock_guard lock(mutex);
                closed = true;
            }
            cv.notify_one();
        }
    } bridge;

    ProcessOptions   procOpts{GOMO_FAKE_GOMOCUP, {}, {}, {}};
    ProcessTransport proc{procOpts};
    REQUIRE(proc.start(bridge));

    EngineGuard engine{gomo_create(nullptr)};
    REQUIRE(engine.handle != nullptr);

    auto procWrite = [](const char* unit, void* ud) -> int {
        auto*                         t = static_cast<ProcessTransport*>(ud);
        std::string_view              sv{unit};
        std::vector<std::string_view> lines;
        while (true) {
            const std::size_t nl = sv.find('\n');
            if (nl == sv.npos) {
                lines.push_back(sv);
                break;
            }
            lines.push_back(sv.substr(0, nl));
            sv.remove_prefix(nl + 1);
        }
        const auto sent = lines.size() == 1 ? t->writeLine(lines[0]) : t->writeLines(lines);
        return sent ? 0 : -1;
    };
    CHECK(parseResult(gomo_set_writer(engine, procWrite, &proc)).ok);

    const char* posJson = R"({
        "schemaVersion": 1,
        "width": 15,
        "height": 15,
        "moves": [{"x": 7, "y": 7}, {"x": 7, "y": 8}]
    })";
    CHECK(parseResult(gomo_start_search(engine, posJson, "{}")).ok);

    std::optional<Coord> bestMove;
    const auto           deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (!bestMove && std::chrono::steady_clock::now() < deadline) {
        std::vector<std::string> batch;
        {
            std::unique_lock lock(bridge.mutex);
            bridge.cv.wait_until(lock, deadline,
                                 [&] { return !bridge.lines.empty() || bridge.closed; });
            batch.swap(bridge.lines);
        }
        for (const std::string& line : batch) {
            CHECK(parseResult(gomo_feed_line(engine, line.c_str())).ok);
        }
        while (const char* evJson = gomo_poll(engine)) {
            const auto ev = parseEvent(evJson);
            if (const auto* m = std::get_if<BestMoveEvent>(&ev)) bestMove = m->coord;
        }
    }
    proc.close();
    REQUIRE(bestMove.has_value());
    CHECK(bestMove->x >= 0);
    CHECK(bestMove->y >= 0);
    CHECK(*bestMove != Coord{7, 7});
    CHECK(*bestMove != Coord{7, 8});
}
#endif

TEST_CASE("wkr13_bad_input: null handle returns JSON error and never crashes") {
    for (const char* raw : {
             gomo_set_rules(nullptr, "{}"),
             gomo_set_options(nullptr, R"({"options":{}})"),
             gomo_start_search(nullptr, kEmpty15x15, "{}"),
             gomo_feed_line(nullptr, "OK"),
             gomo_feed_closed(nullptr),
             gomo_tick(nullptr, 100),
             gomo_stop(nullptr),
             gomo_send_raw(nullptr, "ABOUT"),
             gomo_capabilities(nullptr),
             gomo_state(nullptr),
             gomo_set_sink(nullptr, nullptr, nullptr),
             gomo_set_writer(nullptr, nullptr, nullptr),
         }) {
        const auto res = parseResult(raw);
        CHECK_FALSE(res.ok);
        CHECK(toString(res.code) == "invalidHandle");
        gomo_free(raw);
    }
    CHECK(gomo_poll(nullptr) == nullptr);
    CHECK(gomo_poll_command(nullptr) == nullptr);
    CHECK(gomo_engine_info(nullptr) == nullptr);
    gomo_destroy(nullptr);
    gomo_free(nullptr);
}

TEST_CASE("wkr13_bad_input: invalid JSON, null strings and invalid profiles") {
    // Bad profiles return NULL and populate gomo_last_error() with invalidProfile.
    for (const char* badProfile : {
             "unknown_head foo=bar\n",
             "option bad type=bogus setter=\"INFO X {value}\"\n",
             "fatal regex=\"[\"\n",
             "parse hijack regex=\"^SWAP$\"\n",
         }) {
        CHECK(gomo_create(badProfile) == nullptr);
        const char* errRaw = gomo_last_error();
        const auto  err    = parseResult(errRaw);
        CHECK_FALSE(err.ok);
        CHECK(toString(err.code) == "invalidProfile");
        CHECK_FALSE(err.message.empty());
        gomo_free(errRaw);
    }

    EngineGuard engine{gomo_create(nullptr)};
    REQUIRE(engine.handle != nullptr);
    CHECK(gomo_last_error() == nullptr);

    // Invalid JSON and NULL arguments (each result read before the next call on `engine`).
    const auto expectInvalidJson = [](const char* raw) {
        const auto res = parseResult(raw);
        CHECK_FALSE(res.ok);
        CHECK(toString(res.code) == "invalidJson");
    };
    expectInvalidJson(gomo_set_rules(engine, nullptr));
    expectInvalidJson(gomo_set_rules(engine, "{bad"));
    expectInvalidJson(gomo_set_rules(engine, R"({"schemaVersion":99,"board":"freestyle"})"));
    expectInvalidJson(gomo_set_rules(engine, R"({"board":"bogus"})"));
    expectInvalidJson(gomo_set_options(engine, nullptr));
    expectInvalidJson(gomo_set_options(engine, "not json"));
    expectInvalidJson(gomo_set_options(engine, R"({"schemaVersion":1})"));
    expectInvalidJson(gomo_start_search(engine, nullptr, "{}"));
    expectInvalidJson(gomo_start_search(engine, kEmpty15x15, nullptr));
    expectInvalidJson(gomo_start_search(engine, "{", "{}"));
    expectInvalidJson(gomo_start_search(engine, kEmpty15x15, "[]"));
    expectInvalidJson(
        gomo_start_search(engine, R"({"width":15,"height":15,"moves":[{"x":99,"y":0}]})", "{}"));
    expectInvalidJson(gomo_feed_line(engine, nullptr));
    expectInvalidJson(gomo_feed_line(engine, "line1\nline2"));
    expectInvalidJson(gomo_send_raw(engine, nullptr));
    expectInvalidJson(gomo_send_raw(engine, "a\nb"));
}

TEST_CASE("wkr13_bad_input: calls during search, unsupported, write fail, desync and close") {
    const char* profile =
        "option showDetail type=int min=0 max=3 default=0 setter=\"INFO SHOW_DETAIL {value}\"\n"
        "fatal regex=\"Unknown command\"\n";
    EngineGuard engine{gomo_create(profile)};
    REQUIRE(engine.handle != nullptr);

    // Unsupported rules and options while idle.
    const auto badRules =
        parseResult(gomo_set_rules(engine, R"({"board":"standard","opening":"swap1"})"));
    CHECK_FALSE(badRules.ok);
    CHECK(toString(badRules.code) == "unsupported");

    const auto badOpt = parseResult(gomo_set_options(engine, R"({"options":{"showDetail":99}})"));
    CHECK_FALSE(badOpt.ok);
    CHECK(toString(badOpt.code) == "unsupported");

    const auto unknownOpt =
        parseResult(gomo_set_options(engine, R"({"options":{"noSuchOption":1}})"));
    CHECK_FALSE(unknownOpt.ok);
    CHECK(toString(unknownOpt.code) == "unsupported");

    // Failing writer reports transportFailed cleanly.
    auto failWrite = [](const char*, void*) -> int { return -1; };
    CHECK(parseResult(gomo_set_writer(engine, failWrite, nullptr)).ok);
    const auto failOpt = parseResult(gomo_set_options(engine, R"({"options":{"showDetail":2}})"));
    CHECK_FALSE(failOpt.ok);
    CHECK(toString(failOpt.code) == "transportFailed");
    const auto failSearch = parseResult(gomo_start_search(engine, kEmpty15x15, "{}"));
    CHECK_FALSE(failSearch.ok);
    CHECK(toString(failSearch.code) == "transportFailed");
    CHECK(readState(engine) == "ready");

    // Restore pull writer and start a search: mutating calls during search return Busy.
    CHECK(parseResult(gomo_set_writer(engine, nullptr, nullptr)).ok);
    CHECK(parseResult(gomo_start_search(engine, kEmpty15x15, "{}")).ok);
    CHECK(readState(engine) == "busy");

    const auto expectCode = [](const char* raw, std::string_view expected) {
        const auto res = parseResult(raw);
        CHECK_FALSE(res.ok);
        CHECK(toString(res.code) == expected);
    };
    expectCode(gomo_start_search(engine, kEmpty15x15, "{}"), "busy");
    expectCode(gomo_set_options(engine, R"({"options":{"showDetail":2}})"), "busy");
    expectCode(gomo_set_options(engine, R"({"options":{}})"), "busy");
    expectCode(gomo_set_rules(engine, R"({"board":"freestyle","opening":"free"})"), "busy");

    // Fatal ERROR enters Desynced, emits ErrorEvent, and refuses later calls with NotReady.
    CHECK(parseResult(gomo_feed_line(engine, "ERROR Unknown command: 3")).ok);
    CHECK(readState(engine) == "desynced");
    const char* desyncEvRaw = gomo_poll(engine);
    REQUIRE(desyncEvRaw != nullptr);
    const auto desyncEv = parseEvent(desyncEvRaw);
    REQUIRE(std::holds_alternative<ErrorEvent>(desyncEv));

    expectCode(gomo_start_search(engine, kEmpty15x15, "{}"), "notReady");
    expectCode(gomo_set_options(engine, R"({"options":{"showDetail":1}})"), "notReady");
    expectCode(gomo_set_rules(engine, R"({"board":"freestyle"})"), "notReady");
    expectCode(gomo_stop(engine), "notReady");
    expectCode(gomo_send_raw(engine, "ABOUT"), "notReady");

    // Feed EOF mid-search delivers closed ErrorEvent and transitions to Closed.
    EngineGuard closeEngine{gomo_create(nullptr)};
    REQUIRE(closeEngine.handle != nullptr);
    CHECK(parseResult(gomo_start_search(closeEngine, kEmpty15x15, "{}")).ok);
    CHECK(parseResult(gomo_feed_closed(closeEngine)).ok);
    CHECK(readState(closeEngine) == "closed");
    const char* closedEvRaw = gomo_poll(closeEngine);
    REQUIRE(closedEvRaw != nullptr);
    const auto closedEv = parseEvent(closedEvRaw);
    REQUIRE(std::holds_alternative<ErrorEvent>(closedEv));
    CHECK(toString(parseResult(gomo_start_search(closeEngine, kEmpty15x15, "{}")).code) ==
          "notReady");

    // Destroying a handle mid-search must not invoke the registered sink callback.
    int          sinkCallsDuringDestroy = 0;
    auto         countSink              = [](const char*, void* ud) { ++(*static_cast<int*>(ud)); };
    gomo_engine* midSearch              = gomo_create(nullptr);
    REQUIRE(midSearch != nullptr);
    CHECK(parseResult(gomo_set_sink(midSearch, countSink, &sinkCallsDuringDestroy)).ok);
    CHECK(parseResult(gomo_start_search(midSearch, kEmpty15x15, "{}")).ok);
    gomo_destroy(midSearch);
    CHECK(sinkCallsDuringDestroy == 0);
}

TEST_CASE("wkr18_fields: v1 search flags reach the request and reset between searches") {
    const auto limits = readSearchLimits(R"({"multiPv":3,"minSecondMoveDistance":4,"maxDepth":8})");
    REQUIRE(limits);
    const auto pos = readPosition(kEmpty15x15);
    REQUIRE(pos);
    auto request = gomo::test::makeRequest({}, *pos, limits->limits);
    limits->applyFlags(request);
    CHECK(request.multiPv == 3);
    CHECK(request.minSecondMoveDistance == 4);
    CHECK(request.limits.maxDepth == 8);

    const auto defaults = readSearchLimits("{}");
    REQUIRE(defaults);
    defaults->applyFlags(request);
    CHECK(request.multiPv == 1);
    CHECK(request.minSecondMoveDistance == 0);

    EngineGuard engine{gomo_create(readFileText(GOMO_WKR13_PROFILE).c_str())};
    REQUIRE(engine.handle);
    REQUIRE(parseResult(
                gomo_start_search(engine, kEmpty15x15,
                                  R"({"schemaVersion":1,"multiPv":3,"minSecondMoveDistance":4})"))
                .ok);
    const auto commands = drainCommands(engine);
    REQUIRE_FALSE(commands.empty());
    CHECK(commands.back() == "YXNBEST 3");
    REQUIRE(parseResult(gomo_feed_line(engine, "7,7")).ok);
    REQUIRE(parseResult(gomo_start_search(engine, kEmpty15x15, "{}")).ok);
    const auto next = drainCommands(engine);
    REQUIRE_FALSE(next.empty());
    CHECK(next.back() == "BEGIN");
}

TEST_CASE("wkr18_invalid: reject invalid flags before writing or arming a search") {
    EngineGuard engine{gomo_create(readFileText(GOMO_WKR13_PROFILE).c_str())};
    REQUIRE(engine.handle);
    const auto legacy =
        parseResult(gomo_start_search(engine, kEmpty15x15, R"({"maxDepth":2147483648})"));
    CHECK((legacy.code == ResultCode::InvalidJson));
    for (const char* limits :
         {R"({"multiPv":0})", R"({"multiPv":-2})", R"({"multiPv":2,"minSecondMoveDistance":-1})",
          R"({"multiPv":2147483648})", R"({"minSecondMoveDistance":1.5})", R"({"multiPv":"3"})",
          R"({"minSecondMoveDistance":null})"}) {
        CAPTURE(limits);
        const auto result = parseResult(gomo_start_search(engine, kEmpty15x15, limits));
        CHECK_FALSE(result.ok);
        CHECK((result.code == ResultCode::InvalidValue));
        CHECK(drainCommands(engine).empty());
        CHECK(readState(engine) == "ready");
    }
    CHECK(parseResult(
              gomo_start_search(engine, kEmpty15x15, R"({"multiPv":1,"minSecondMoveDistance":0})"))
              .ok);
}

TEST_CASE("wkr19_fatal: Rapfi ERROR while idle desyncs without a search event") {
    EngineGuard engine{gomo_create(readFileText(GOMO_WKR13_PROFILE).c_str())};
    REQUIRE(engine.handle);
    REQUIRE(parseResult(gomo_feed_line(engine, "MESSAGE ERROR Unknown command")).ok);
    REQUIRE(readState(engine) == "ready");
    REQUIRE(parseResult(gomo_feed_line(engine, "ERROR Unknown command")).ok);
    CHECK(readState(engine) == "desynced");
    CHECK(drainEvents(engine).empty());
}

TEST_CASE("wkr19_margin: Rapfi styleMargin writes only values in the engine range") {
    EngineGuard engine{gomo_create(readFileText(GOMO_WKR13_PROFILE).c_str())};
    REQUIRE(engine.handle);
    const auto setMargin = [&](int value) {
        const auto options = R"({"options":{"styleMargin":)" + std::to_string(value) + "}}";
        return parseResult(gomo_set_options(engine, options.c_str()));
    };

    for (int value : {60, 0, 6000}) {
        REQUIRE(setMargin(value).ok);
        CHECK(drainCommands(engine) ==
              std::vector<std::string>{"INFO STYLE_MARGIN " + std::to_string(value)});
    }
    for (int value : {-1, 6001}) {
        CHECK_FALSE(setMargin(value).ok);
        CHECK(drainCommands(engine).empty());
    }
}
