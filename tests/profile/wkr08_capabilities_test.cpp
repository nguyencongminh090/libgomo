// WKR-08: capabilities declared in profiles, adapter defaults, requestStop() and EngineInfo
// learned from identification replies (ADR-08).
#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gomo/core/capabilities.hpp"
#include "gomo/core/engine_info.hpp"
#include "gomo/core/engine_port.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/gtp/gtp_engine.hpp"
#include "gomo/katagomo/katagomo_engine.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/profile/loader.hpp"
#include "gomo/profile/profile.hpp"
#include "gomo/transport/transport.hpp"

#ifdef GOMO_FAKE_GOMOCUP
#include "gomo/process/process_transport.hpp"
#endif

namespace {

using namespace gomo;

// Minimal EnginePort overriding only the pre-WKR-08 pure virtuals (proves no pure virtual added).
class MinimalEngine final : public EnginePort {
  public:
    bool                             supports(const Rules&) const override { return true; }
    std::expected<void, EngineError> setRules(const Rules&) override { return {}; }
    std::expected<void, EngineError> startSearch(const Position&, const Limits&,
                                                 EventSink&) override {
        return {};
    }
    void                             stop() override { ++stopCalls; }
    std::expected<void, EngineError> sendRaw(std::string_view) override { return {}; }

    int stopCalls{0};
};

// Scriptable in-memory transport for adapter tests.
class FakeTransport final : public Transport {
  public:
    std::expected<void, TransportError> start(TransportListener& listener) override {
        listener_ = &listener;
        return {};
    }

    std::expected<void, TransportError> writeLine(std::string_view line) override {
        sent.emplace_back(line);
        return {};
    }

    void close() override {
        if (closed_) return;
        closed_ = true;
        if (listener_) listener_->onClosed(CloseReason::Requested);
    }

    void receive(std::string_view line) {
        if (listener_) listener_->onLine(line);
    }

    std::vector<std::string> sent;

  private:
    TransportListener* listener_{nullptr};
    bool               closed_{false};
};

struct RecordingSink final : EventSink {
    void                     onEvent(const SearchEvent& event) override { events.push_back(event); }
    std::vector<SearchEvent> events;
};

bool hasSent(const FakeTransport& transport, std::string_view line) {
    return std::ranges::contains(transport.sent, line);
}

}  // namespace

TEST_CASE("wkr08_declare: EnginePort defaults are unknown and requestStop returns Unsupported") {
    MinimalEngine engine;
    const auto    caps = engine.capabilities();
    CHECK(caps == Capabilities{});
    CHECK_FALSE(caps.canStop);
    CHECK_FALSE(caps.blocksHost);
    CHECK_FALSE(caps.enforceableDeadline);
    CHECK_FALSE(caps.rectangularBoards);
    CHECK(caps.maxMultiPv == 0);
    CHECK_FALSE(caps.analysisCommand);
    CHECK(engine.requestStop() == StopResult::Unsupported);
    CHECK(engine.stopCalls == 0);
    CHECK_FALSE(engine.engineInfo().has_value());
}

TEST_CASE("wkr08_declare: profile loader parses capabilities head, layers and rejects bad lines") {
    profile::Profile multi;
    auto             res =
        profile::load("rapfi-multi.prof",
                      "capabilities can_stop=true blocks_host=false enforceable_deadline=true "
                      "rectangular=yes max_multi_pv=8 analysis=on\n",
                      multi);
    CHECK(res.errors.empty());
    CHECK(res.unknown.empty());
    CHECK_FALSE(multi.capabilities.empty());
    CHECK(multi.capabilities.resolve() == Capabilities{.canStop             = true,
                                                       .blocksHost          = false,
                                                       .enforceableDeadline = true,
                                                       .rectangularBoards   = true,
                                                       .maxMultiPv          = 8,
                                                       .analysisCommand     = true});

    // Layering a single-thread overlay keeps untouched fields and drops enforceableDeadline.
    profile::Profile single = multi;
    auto             over   = profile::load(
        "rapfi-single.prof",
        "capabilities can_stop=false blocks_host=true enforceable_deadline=false\n", single);
    CHECK(over.errors.empty());
    CHECK(single.capabilities.resolve() == Capabilities{.canStop             = false,
                                                        .blocksHost          = true,
                                                        .enforceableDeadline = false,
                                                        .rectangularBoards   = true,
                                                        .maxMultiPv          = 8,
                                                        .analysisCommand     = true});

    // Omitting enforceable_deadline when !canStop && blocksHost forces enforceableDeadline=false.
    profile::Profile implicit;
    CHECK(profile::load("p.prof", "capabilities can_stop=false blocks_host=true\n", implicit)
              .errors.empty());
    const Capabilities resolved = gomocupProfileCapabilities(implicit);
    CHECK_FALSE(resolved.canStop);
    CHECK(resolved.blocksHost);
    CHECK_FALSE(resolved.enforceableDeadline);
    CHECK(resolved.rectangularBoards);

    // Invalid capability lines report errors and leave the profile untouched.
    const std::vector<std::string> badLines = {
        "capabilities\n",
        "capabilities unknown_key=true\n",
        "capabilities can_stop=true can_stop=false\n",
        "capabilities can_stop=maybe\n",
        "capabilities max_multi_pv=-1\n",
        "capabilities max_multi_pv=many\n",
        "capabilities bareword\n",
    };
    for (const auto& line : badLines) {
        CAPTURE(line);
        profile::Profile p;
        auto             bad = profile::load("bad.prof", line, p);
        CHECK(bad.errors.size() == 1);
        CHECK(p.capabilities.empty());
    }
}

TEST_CASE("wkr08_declare: profile capabilities, adapter defaults and requestStop behavior") {
    // Empty profile gives Gomocup adapter defaults.
    profile::Profile empty;
    CHECK(empty.capabilities.empty());
    CHECK(gomocupProfileCapabilities(empty) == GomocupEngine::defaultCapabilities());

    // Gomocup with default capabilities can stop and writes YXSTOP.
    {
        FakeTransport transport;
        GomocupEngine engine(transport, gomocupProfileCapabilities(empty));
        REQUIRE(engine.open());
        CHECK(engine.capabilities().canStop);
        CHECK_FALSE(engine.capabilities().blocksHost);
        CHECK(engine.capabilities().enforceableDeadline);
        CHECK(engine.capabilities().rectangularBoards);
        CHECK(transport.sent.empty());  // no probing

        auto          pos = Position::create(15, 15);
        RecordingSink sink;
        REQUIRE(engine.startSearch(*pos, Limits{}, sink));
        CHECK(engine.requestStop() == StopResult::Sent);
        CHECK(hasSent(transport, "YXSTOP"));
        transport.receive("7,7");
    }

    // Single-thread profile: canStop=false, blocksHost=true -> requestStop is Unsupported, no wire
    // YXSTOP is written.
    {
        profile::Profile single;
        REQUIRE(profile::load("single.prof",
                              "capabilities can_stop=false blocks_host=true "
                              "enforceable_deadline=false rectangular=true max_multi_pv=4 "
                              "analysis=false\n",
                              single)
                    .errors.empty());

        FakeTransport  transport;
        GomocupEngine  engine(transport, gomocupProfileCapabilities(single));
        DeadlineEngine wrapped(engine);
        REQUIRE(engine.open());

        const Capabilities expected{.canStop             = false,
                                    .blocksHost          = true,
                                    .enforceableDeadline = false,
                                    .rectangularBoards   = true,
                                    .maxMultiPv          = 4,
                                    .analysisCommand     = false};
        CHECK(engine.capabilities() == expected);
        CHECK(wrapped.capabilities() == expected);

        auto          pos = Position::create(15, 15);
        RecordingSink sink;
        REQUIRE(wrapped.startSearch(*pos, Limits{}, sink));
        CHECK(engine.requestStop() == StopResult::Unsupported);
        CHECK(wrapped.requestStop() == StopResult::Unsupported);
        engine.stop();
        CHECK_FALSE(hasSent(transport, "YXSTOP"));
        transport.receive("7,7");
    }

    // GTP and KataGomo default to canStop=false and return Unsupported from requestStop().
    {
        FakeTransport transport;
        GtpEngine     gtp(transport);
        REQUIRE(gtp.open());
        CHECK_FALSE(gtp.capabilities().canStop);
        CHECK(gtp.capabilities().rectangularBoards);
        CHECK(gtp.capabilities().analysisCommand);
        CHECK(gtp.requestStop() == StopResult::Unsupported);

        // A profile can override GTP defaults when resolved against GtpEngine::defaultCapabilities.
        profile::Profile gtpProf;
        REQUIRE(profile::load("gtp.prof", "capabilities max_multi_pv=6\n", gtpProf).errors.empty());
        FakeTransport transport2;
        GtpEngine     gtpCustom(transport2,
                                gtpProf.capabilities.resolve(GtpEngine::defaultCapabilities()));
        CHECK_FALSE(gtpCustom.capabilities().canStop);
        CHECK(gtpCustom.capabilities().maxMultiPv == 6);
    }

    {
        FakeTransport  transport;
        KataGomoEngine kata(transport);
        REQUIRE(kata.open());
        CHECK_FALSE(kata.capabilities().canStop);
        CHECK_FALSE(kata.capabilities().rectangularBoards);
        CHECK(kata.requestStop() == StopResult::Unsupported);
    }
}

TEST_CASE("wkr08_info: parseGomocupAbout extracts name, version and author") {
    const auto full = parse::parseGomocupAbout(
        R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")");
    REQUIRE(full.has_value());
    CHECK(*full == EngineInfo{"Rapfi", "0.44.01", "Rapfi developers"});

    const auto commaInQuote =
        parse::parseGomocupAbout(R"a(name="Rapfi", version="0.44 (g++, x)", author="A, B")a");
    REQUIRE(commaInQuote.has_value());
    CHECK(*commaInQuote == EngineInfo{"Rapfi", "0.44 (g++, x)", "A, B"});

    const auto minimal = parse::parseGomocupAbout(R"(name="OnlyName")");
    REQUIRE(minimal.has_value());
    CHECK(*minimal == EngineInfo{"OnlyName", "", ""});

    const auto reordered =
        parse::parseGomocupAbout(R"(author="Kai Sun", version="2018", name="Yixin")");
    REQUIRE(reordered.has_value());
    CHECK(*reordered == EngineInfo{"Yixin", "2018", "Kai Sun"});

    CHECK_FALSE(parse::parseGomocupAbout("7,7").has_value());
    CHECK_FALSE(parse::parseGomocupAbout("MESSAGE depth 10 ev 34").has_value());
    CHECK_FALSE(parse::parseGomocupAbout("ERROR Unknown command").has_value());
    CHECK_FALSE(parse::parseGomocupAbout(R"(version="1.0", author="NoName")").has_value());
    CHECK_FALSE(parse::parseGomocupAbout(R"(name="")").has_value());
}

TEST_CASE("wkr08_info: adapters populate EngineInfo from identification replies") {
    // GomocupEngine learns EngineInfo from ABOUT reply (idle sendRaw and DeadlineEngine).
    {
        FakeTransport  transport;
        GomocupEngine  engine(transport);
        DeadlineEngine wrapped(engine);
        REQUIRE(engine.open());
        CHECK_FALSE(engine.engineInfo().has_value());
        CHECK_FALSE(wrapped.engineInfo().has_value());
        CHECK(transport.sent.empty());  // no automatic probing on open()

        REQUIRE(engine.sendRaw("ABOUT"));
        CHECK(hasSent(transport, "ABOUT"));
        transport.receive(
            R"(name="Rapfi", version="0.44.01", author="Rapfi developers", country="China")");

        const EngineInfo expected{"Rapfi", "0.44.01", "Rapfi developers"};
        REQUIRE(engine.engineInfo().has_value());
        CHECK(*engine.engineInfo() == expected);
        REQUIRE(wrapped.engineInfo().has_value());
        CHECK(*wrapped.engineInfo() == expected);
    }

    // GomocupEngine also learns EngineInfo during an Until ABOUT command without dropping events.
    {
        FakeTransport transport;
        GomocupEngine engine(transport);
        REQUIRE(engine.open());
        RecordingSink sink;
        Command       about{.name       = "ABOUT",
                            .completion = Command::Until{[](const SearchEvent&) { return true; }}};
        REQUIRE(engine.execute(about, sink));
        transport.receive(R"(name="FakeEngine", version="1.2", author="Test Team")");
        REQUIRE(engine.engineInfo().has_value());
        CHECK(*engine.engineInfo() == EngineInfo{"FakeEngine", "1.2", "Test Team"});
        CHECK(sink.events.size() == 1);
    }

    // GtpEngine learns name and version from GTP identification commands.
    {
        FakeTransport transport;
        GtpEngine     gtp(transport);
        REQUIRE(gtp.open());
        CHECK_FALSE(gtp.engineInfo().has_value());

        REQUIRE(gtp.sendRaw("name"));
        transport.receive("= KataGomo");
        transport.receive("");
        REQUIRE(gtp.engineInfo().has_value());
        CHECK(*gtp.engineInfo() == EngineInfo{"KataGomo", "", ""});

        REQUIRE(gtp.sendRaw("version"));
        transport.receive("= 1.15.0");
        transport.receive("");
        REQUIRE(gtp.engineInfo().has_value());
        CHECK(*gtp.engineInfo() == EngineInfo{"KataGomo", "1.15.0", ""});

        // A failed reply leaves EngineInfo unchanged.
        REQUIRE(gtp.sendRaw("name"));
        transport.receive("? unknown command");
        transport.receive("");
        CHECK(*gtp.engineInfo() == EngineInfo{"KataGomo", "1.15.0", ""});
    }

    // KataGomoEngine learns EngineInfo from an ABOUT reply.
    {
        FakeTransport  transport;
        KataGomoEngine kata(transport);
        REQUIRE(kata.open());
        CHECK_FALSE(kata.engineInfo().has_value());
        REQUIRE(kata.sendRaw("ABOUT"));
        transport.receive(R"(name="KataGomo", version="1.15", author="KataGo")");
        REQUIRE(kata.engineInfo().has_value());
        CHECK(*kata.engineInfo() == EngineInfo{"KataGomo", "1.15", "KataGo"});
    }
}

#ifdef GOMO_FAKE_GOMOCUP
TEST_CASE("wkr08_info: real fake_gomocup process replies to ABOUT and requestStop interrupts") {
    struct SyncSink final : EventSink {
        void onEvent(const SearchEvent& event) override {
            {
                std::lock_guard lock(m);
                events.push_back(event);
                if (!waitTerminal || isTerminal(event)) done = true;
            }
            cv.notify_all();
        }
        bool wait() {
            std::unique_lock lock(m);
            return cv.wait_for(lock, std::chrono::seconds{5}, [this] { return done; });
        }
        std::vector<SearchEvent> snapshot() {
            std::lock_guard lock(m);
            return events;
        }
        void reset(bool terminalOnly) {
            std::lock_guard lock(m);
            events.clear();
            done         = false;
            waitTerminal = terminalOnly;
        }
        std::mutex               m;
        std::condition_variable  cv;
        std::vector<SearchEvent> events;
        bool                     done{false};
        bool                     waitTerminal{false};
    };

    profile::Profile prof;
    REQUIRE(profile::load("multi.prof",
                          "capabilities can_stop=true blocks_host=false enforceable_deadline=true "
                          "rectangular=true max_multi_pv=4 analysis=true\n",
                          prof)
                .errors.empty());

    SyncSink       sink;
    ProcessOptions opts;
    opts.program = GOMO_FAKE_GOMOCUP;
    opts.args    = {"--think"};
    ProcessTransport transport(opts);
    GomocupEngine    engine(transport, gomocupProfileCapabilities(prof));
    REQUIRE(engine.open());
    CHECK(engine.capabilities().canStop);
    CHECK(engine.capabilities().maxMultiPv == 4);

    Command about{.name       = "ABOUT",
                  .completion = Command::Until{[](const SearchEvent&) { return true; }}};
    REQUIRE(engine.execute(about, sink));
    REQUIRE(sink.wait());
    REQUIRE(engine.engineInfo().has_value());
    CHECK(*engine.engineInfo() == EngineInfo{"fake", "1.0", "libgomo tests"});

    sink.reset(true);
    auto pos = Position::create(15, 15);
    REQUIRE(engine.startSearch(*pos, Limits{}, sink));
    CHECK(engine.requestStop() == StopResult::Sent);
    REQUIRE(sink.wait());
    const auto received = sink.snapshot();
    REQUIRE_FALSE(received.empty());
    CHECK(std::holds_alternative<BestMoveEvent>(received.back()));
}
#endif
