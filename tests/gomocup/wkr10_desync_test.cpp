#include <doctest.h>

#include <chrono>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gomo/engine/deadline_engine.hpp"
#include "gomo/engine/manual_scheduler.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/transport/pump_transport.hpp"

namespace {

using namespace gomo;

struct RecordingSink final : EventSink {
    void onEvent(const SearchEvent& event) override {
        events.push_back(event);
        if (onReceive) onReceive(event);
    }

    std::vector<SearchEvent>                events;
    std::function<void(const SearchEvent&)> onReceive;
};

class MinimalEngine final : public EnginePort {
  public:
    bool                             supports(const Rules&) const override { return true; }
    std::expected<void, EngineError> setRules(const Rules&) override { return {}; }
    std::expected<void, EngineError> startSearch(const Position&, const Limits&,
                                                 EventSink&) override {
        return {};
    }
    void                             stop() override {}
    std::expected<void, EngineError> sendRaw(std::string_view) override { return {}; }
};

profile::Profile loadProfile(std::string_view text) {
    profile::Profile profile;
    const auto       result = profile::load("fatal.ext", text, profile);
    REQUIRE(result.errors.empty());
    CHECK(result.unknown.empty());
    return profile;
}

Position defaultBoard() {
    auto pos = Position::create(15, 15);
    REQUIRE(pos);
    return std::move(*pos);
}

}  // namespace

TEST_CASE("wkr10_loader: fatal error patterns load, layer, compile and reject bad lines") {
    profile::Profile profile;
    const auto       first = profile::load("a.ext", R"(
fatal regex="^ERROR Unknown command"
fatal regex="^ERROR Out of sync"
fatal
fatal regex=""
fatal regex="([unclosed"
fatal regex="^ERROR A" regex="^ERROR B"
fatal pattern="^ERROR A"
fatal bareword
)",
                                           profile);
    CHECK(first.errors.size() == 6);
    CHECK(first.unknown.empty());
    REQUIRE(profile.fatalErrors.size() == 2);
    CHECK(profile.fatalErrors[0].pattern == "^ERROR Unknown command");
    CHECK(profile.fatalErrors[0].source == profile::Source{"a.ext", 2});
    CHECK(profile.fatalErrors[1].pattern == "^ERROR Out of sync");
    CHECK(profile.fatalErrors[1].source == profile::Source{"a.ext", 3});

    const auto second = profile::load("b.ext", "fatal regex=\"^ERROR Fatal\"\n", profile);
    CHECK(second.errors.empty());
    REQUIRE(profile.fatalErrors.size() == 3);

    auto matcher = gomocupProfileFatalErrors(profile);
    REQUIRE(matcher.has_value());
    REQUIRE(*matcher);
    CHECK((*matcher)("ERROR Unknown command: 3"));
    CHECK((*matcher)("ERROR Out of sync"));
    CHECK((*matcher)("ERROR Fatal crash"));
    CHECK_FALSE((*matcher)("ERROR Max memory too small"));

    profile::Profile empty;
    auto             emptyMatcher = gomocupProfileFatalErrors(empty);
    REQUIRE(emptyMatcher.has_value());
    CHECK_FALSE(*emptyMatcher);

    profile::Profile badEmpty;
    badEmpty.fatalErrors.push_back(profile::FatalErrorDef{.pattern = ""});
    CHECK_FALSE(profile::fatalErrorMatcher(badEmpty).has_value());

    profile::Profile badRegex;
    badRegex.fatalErrors.push_back(profile::FatalErrorDef{.pattern = "("});
    CHECK_FALSE(profile::fatalErrorMatcher(badRegex).has_value());
}

TEST_CASE("wkr10_desync: fatal ERROR ends search, enters Desynced and blocks later searches") {
    MinimalEngine minimal;
    CHECK(minimal.state() == EngineState::Ready);

    const auto profile      = loadProfile(R"(
option strength type=int min=0 max=100 setter="INFO STRENGTH {value}"
fatal regex="^ERROR Unknown command"
)");
    auto       fatalMatcher = gomocupProfileFatalErrors(profile);
    REQUIRE(fatalMatcher.has_value());

    std::vector<std::string> sent;
    PumpTransport   transport([&](std::string_view line) -> std::expected<void, TransportError> {
        sent.emplace_back(line);
        return {};
    });
    GomocupEngine   engine(transport, {}, {}, {}, encode::gomocupBlocks(),
                           GomocupEngine::defaultCapabilities(), profile.options, *fatalMatcher);
    ManualScheduler scheduler;
    DeadlineEngine  deadline(engine, {.grace = std::chrono::milliseconds{500}}, scheduler);
    EnginePort&     port = deadline;

    CHECK(engine.state() == EngineState::Closed);
    CHECK(port.state() == EngineState::Closed);
    REQUIRE(engine.open());
    CHECK(engine.state() == EngineState::Ready);
    CHECK(port.state() == EngineState::Ready);

    const Position             board = defaultBoard();
    RecordingSink              sink;
    EngineState                stateInCallback = EngineState::Ready;
    std::optional<EngineError> reentrantStart;
    sink.onReceive = [&](const SearchEvent& event) {
        if (std::holds_alternative<ErrorEvent>(event)) {
            stateInCallback = port.state();
            auto retry      = port.startSearch(board, {}, sink);
            if (!retry) reentrantStart = retry.error();
        }
    };

    REQUIRE(port.startSearch(board, {.turnTime = std::chrono::milliseconds{1000}}, sink));
    CHECK(engine.state() == EngineState::Busy);
    CHECK(port.state() == EngineState::Busy);
    CHECK(scheduler.pending() == 1);

    // Non-fatal ERROR lines keep GOMO-04 behaviour and do not end the search or desync.
    transport.feed("ERROR Max memory too small");
    transport.feed("ERROR");
    CHECK(transport.pump() == 2);
    CHECK(engine.state() == EngineState::Busy);
    CHECK(port.state() == EngineState::Busy);
    REQUIRE(sink.events.size() == 2);
    CHECK(sink.events[0] == SearchEvent{MessageEvent{"ERROR Max memory too small"}});
    CHECK(sink.events[1] == SearchEvent{MessageEvent{"ERROR"}});

    // Fatal ERROR ends the search with an ErrorEvent and enters Desynced immediately.
    transport.feed("ERROR Unknown command: 3");
    CHECK(transport.pump() == 1);
    REQUIRE(sink.events.size() == 3);
    const auto* err = std::get_if<ErrorEvent>(&sink.events[2]);
    REQUIRE(err);
    CHECK(err->message.find("desynced") != std::string::npos);
    CHECK(err->message.find("ERROR Unknown command: 3") != std::string::npos);
    CHECK(stateInCallback == EngineState::Desynced);
    CHECK(reentrantStart == EngineError::NotReady);
    CHECK(engine.state() == EngineState::Desynced);
    CHECK(port.state() == EngineState::Desynced);
    CHECK(scheduler.pending() == 0);

    // Late lines after desync do not reach the old sink or clear Desynced.
    transport.feed("7,7");
    CHECK(transport.pump() == 1);
    CHECK(sink.events.size() == 3);
    CHECK(engine.state() == EngineState::Desynced);

    // Later searches, options and commands answer NotReady and write nothing.
    const auto sentBefore = sent.size();
    CHECK(port.startSearch(board, {}, sink) == std::unexpected(EngineError::NotReady));
    CHECK(engine.startSearch(board, {}, sink) == std::unexpected(EngineError::NotReady));
    CHECK(port.setOption("strength", 50) == std::unexpected(EngineError::NotReady));
    CHECK(engine.execute(Command{.name = "ABOUT"}, sink) == std::unexpected(EngineError::NotReady));
    CHECK(deadline.execute(Command{.name = "ABOUT"}, sink) ==
          std::unexpected(EngineError::NotReady));
    CHECK(sent.size() == sentBefore);

    // Closing moves state to Closed; a replacement transport starts Ready again.
    transport.close();
    CHECK(engine.state() == EngineState::Closed);
    CHECK(port.state() == EngineState::Closed);

    PumpTransport replacement(
        [](std::string_view) -> std::expected<void, TransportError> { return {}; });
    GomocupEngine fresh(replacement, {}, {}, {}, encode::gomocupBlocks(),
                        GomocupEngine::defaultCapabilities(), profile.options, *fatalMatcher);
    REQUIRE(fresh.open());
    CHECK(fresh.state() == EngineState::Ready);
    RecordingSink freshSink;
    REQUIRE(fresh.startSearch(board, {}, freshSink));
    replacement.feed("7,7");
    CHECK(replacement.pump() == 1);
    CHECK(freshSink.events == std::vector<SearchEvent>{BestMoveEvent{{7, 7}}});
    CHECK(fresh.state() == EngineState::Ready);
}

TEST_CASE("wkr10_desync: non-fatal ERRORs, missing patterns and non-ERROR lines stay non-fatal") {
    const Position board = defaultBoard();

    // Without fatal patterns, ERROR Unknown command: 3 follows GOMO-04 (MessageEvent).
    {
        PumpTransport transport(
            [](std::string_view) -> std::expected<void, TransportError> { return {}; });
        GomocupEngine engine(transport);
        REQUIRE(engine.open());
        RecordingSink sink;
        REQUIRE(engine.startSearch(board, {}, sink));
        transport.feed("ERROR Unknown command: 3");
        transport.feed("7,7");
        CHECK(transport.pump() == 2);
        CHECK(sink.events == std::vector<SearchEvent>{MessageEvent{"ERROR Unknown command: 3"},
                                                      BestMoveEvent{{7, 7}}});
        CHECK(engine.state() == EngineState::Ready);
    }

    // Even with a broad pattern, only explicit ERROR lines enter Desynced.
    {
        const auto profile = loadProfile("fatal regex=\"Unknown command\"\n");
        auto       matcher = gomocupProfileFatalErrors(profile);
        REQUIRE(matcher.has_value());

        // Custom parser returning ErrorEvent on a non-ERROR line must still not desync.
        parse::LineParser custom = [](std::string_view line) -> SearchEvent {
            if (line == "INFO Unknown command") return ErrorEvent{"custom"};
            return parse::parseGomocupLine(line);
        };

        PumpTransport transport(
            [](std::string_view) -> std::expected<void, TransportError> { return {}; });
        GomocupEngine engine(transport, custom, {}, {}, encode::gomocupBlocks(),
                             GomocupEngine::defaultCapabilities(), {}, *matcher);
        REQUIRE(engine.open());
        RecordingSink sink;
        REQUIRE(engine.startSearch(board, {}, sink));
        transport.feed("MESSAGE ERROR Unknown command: 3");
        transport.feed("Unknown command: 3");
        transport.feed("INFO Unknown command");
        transport.feed("ERROR Unknown rule id");
        transport.feed("7,7");
        CHECK(transport.pump() == 5);
        CHECK(engine.state() == EngineState::Ready);
        REQUIRE(sink.events.size() == 5);
        CHECK(sink.events[0] == SearchEvent{MessageEvent{"ERROR Unknown command: 3"}});
        CHECK(sink.events[1] == SearchEvent{UnparsedEvent{"Unknown command: 3"}});
        CHECK(sink.events[2] == SearchEvent{MessageEvent{"INFO Unknown command"}});
        CHECK(sink.events[3] == SearchEvent{MessageEvent{"ERROR Unknown rule id"}});
        CHECK(sink.events[4] == SearchEvent{BestMoveEvent{{7, 7}}});
    }
}

TEST_CASE("wkr10_desync: fatal ERROR aborts frames, drops forced commands, ends Until and idle") {
    const Position board = defaultBoard();

    // Open frame + queued forced command + fatal ERROR.
    {
        const auto profile = loadProfile(R"(
frame pv open="^INFO PV [0-9]+$" body="^INFO " close="^INFO PV DONE$"
fatal regex="^ERROR Unknown command"
)");
        auto       frames  = gomocupProfileFrames(profile);
        auto       matcher = gomocupProfileFatalErrors(profile);
        REQUIRE(frames.has_value());
        REQUIRE(matcher.has_value());

        std::vector<std::string> sent;
        PumpTransport transport([&](std::string_view line) -> std::expected<void, TransportError> {
            sent.emplace_back(line);
            return {};
        });
        GomocupEngine engine(transport, {}, {}, std::move(*frames), encode::gomocupBlocks(),
                             GomocupEngine::defaultCapabilities(), {}, *matcher);
        REQUIRE(engine.open());

        RecordingSink searchSink;
        RecordingSink cmdSink;
        REQUIRE(engine.startSearch(board, {}, searchSink));
        REQUIRE(engine.execute(Command{.name = "QUEUED_CMD"}, cmdSink, {.force = true}));
        const auto sentBefore = sent.size();

        transport.feed("INFO PV 0");
        transport.feed("INFO DEPTH 4");
        transport.feed("ERROR Unknown command: 3");
        CHECK(transport.pump() == 3);

        // Aborted frame lines arrive before the fatal ErrorEvent; queued command is dropped.
        REQUIRE(searchSink.events.size() == 3);
        CHECK(searchSink.events[0] == SearchEvent{UnparsedEvent{"INFO PV 0"}});
        CHECK(searchSink.events[1] == SearchEvent{UnparsedEvent{"INFO DEPTH 4"}});
        CHECK(std::holds_alternative<ErrorEvent>(searchSink.events[2]));
        REQUIRE(cmdSink.events.size() == 1);
        CHECK(std::holds_alternative<ErrorEvent>(cmdSink.events[0]));
        CHECK(sent.size() == sentBefore);
        CHECK(engine.state() == EngineState::Desynced);
    }

    // Until command ends on fatal ERROR even when its predicate returns false.
    {
        const auto profile = loadProfile("fatal regex=\"^ERROR Unknown command\"\n");
        auto       matcher = gomocupProfileFatalErrors(profile);
        REQUIRE(matcher.has_value());

        PumpTransport transport(
            [](std::string_view) -> std::expected<void, TransportError> { return {}; });
        GomocupEngine engine(transport, {}, {}, {}, encode::gomocupBlocks(),
                             GomocupEngine::defaultCapabilities(), {}, *matcher);
        REQUIRE(engine.open());

        RecordingSink sink;
        Command       cmd{.name       = "YXTEST",
                          .completion = Command::Until{[](const SearchEvent&) { return false; }}};
        REQUIRE(engine.execute(cmd, sink));
        transport.feed("ERROR Unknown command: 9");
        CHECK(transport.pump() == 1);
        REQUIRE(sink.events.size() == 1);
        CHECK(std::holds_alternative<ErrorEvent>(sink.events[0]));
        CHECK(engine.state() == EngineState::Desynced);
    }

    // Fatal ERROR arriving while idle still enters Desynced.
    {
        const auto profile = loadProfile("fatal regex=\"^ERROR Unknown command\"\n");
        auto       matcher = gomocupProfileFatalErrors(profile);
        REQUIRE(matcher.has_value());

        PumpTransport transport(
            [](std::string_view) -> std::expected<void, TransportError> { return {}; });
        GomocupEngine engine(transport, {}, {}, {}, encode::gomocupBlocks(),
                             GomocupEngine::defaultCapabilities(), {}, *matcher);
        REQUIRE(engine.open());
        REQUIRE(engine.sendRaw("BOGUS"));
        transport.feed("ERROR Unknown command: BOGUS");
        CHECK(transport.pump() == 1);
        CHECK(engine.state() == EngineState::Desynced);
        RecordingSink sink;
        CHECK(engine.startSearch(board, {}, sink) == std::unexpected(EngineError::NotReady));
    }

    // Late fatal ERROR after a DeadlineEngine timeout clears detached state and stays Desynced.
    {
        const auto profile = loadProfile("fatal regex=\"^ERROR Unknown command\"\n");
        auto       matcher = gomocupProfileFatalErrors(profile);
        REQUIRE(matcher.has_value());

        PumpTransport transport(
            [](std::string_view) -> std::expected<void, TransportError> { return {}; });
        GomocupEngine   engine(transport, {}, {}, {}, encode::gomocupBlocks(),
                               GomocupEngine::defaultCapabilities(), {}, *matcher);
        ManualScheduler scheduler;
        DeadlineEngine  deadline(engine, {.grace = std::chrono::milliseconds{100}}, scheduler);
        REQUIRE(engine.open());

        RecordingSink sink;
        REQUIRE(deadline.startSearch(board, {.turnTime = std::chrono::milliseconds{50}}, sink));
        scheduler.advance(std::chrono::milliseconds{300});
        REQUIRE(sink.events.size() == 1);
        CHECK(sink.events[0] == SearchEvent{ErrorEvent{"engine did not answer"}});
        CHECK(deadline.state() == EngineState::Busy);

        transport.feed("ERROR Unknown command: 3");
        CHECK(transport.pump() == 1);
        CHECK(sink.events.size() == 1);
        CHECK(engine.state() == EngineState::Desynced);
        CHECK(deadline.state() == EngineState::Desynced);
        CHECK(deadline.startSearch(board, {}, sink) == std::unexpected(EngineError::NotReady));
    }
}
