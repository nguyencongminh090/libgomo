// LIVE-04: each engine's destructor closes its started transport, so the natural declaration
// order (sink, transport, engine) survives a throw without test::CloseOnUnwind.
#include <doctest.h>

#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gtp/gtp_engine.hpp"
#include "gomo/katagomo/katagomo_engine.hpp"
#include "gomo/process/process_transport.hpp"

using namespace gomo;
using namespace std::chrono_literals;

#ifdef GOMO_FAKE_GOMOCUP
namespace {

Position threeMoves() {
    auto p = Position::create(15, 15);
    REQUIRE(p);
    REQUIRE(p->play({7, 7}));
    REQUIRE(p->play({8, 7}));
    REQUIRE(p->play({7, 8}));
    return *p;
}

struct Recorder final : EventSink {
    void onEvent(const SearchEvent& e) override {
        std::lock_guard lock(m);
        events.push_back(e);
    }
    std::mutex               m;
    std::vector<SearchEvent> events;
};

ProcessOptions silentFake() {
    ProcessOptions o;
    o.program = GOMO_FAKE_GOMOCUP;
    o.args    = {"--silent"};
    return o;
}

// Starts a search that never answers, then leaves the scope by a throw with the transport
// still open. Without the destructor's close, ~ProcessTransport delivers onClosed to the
// destroyed engine (pure virtual call, LIVE-02).
template <typename Engine, typename... Extra> void abandon(Recorder& sink, Extra&&... extra) {
    bool thrown = false;
    try {
        ProcessTransport t(silentFake());
        Engine           engine(t, std::forward<Extra>(extra)...);
        REQUIRE(engine.open());
        Limits lim;
        lim.turnTime = 1000ms;
        REQUIRE(engine.startSearch(threeMoves(), lim, sink));
        throw std::runtime_error("abandoned");  // stands in for a failed REQUIRE
    } catch (const std::runtime_error&) { thrown = true; }
    CHECK(thrown);
}

// The search was still running, so the close in the destructor ended it.
void checkClosedSearch(Recorder& sink) {
    std::lock_guard lock(sink.m);
    REQUIRE_FALSE(sink.events.empty());
    const auto* error = std::get_if<ErrorEvent>(&sink.events.back());
    REQUIRE(error);
    CHECK(error->message == "engine connection closed");
}

// Lines the silent fake reads without a reply, so the search stays open.
EncodedRequest silentScript(const SearchRequest&) {
    return std::vector<std::string>{"INFO timeout_turn 1000"};
}

}  // namespace

TEST_CASE("live04_gomocup: destroying the engine closes its open transport, no abort") {
    Recorder sink;
    abandon<GomocupEngine>(sink);
    checkClosedSearch(sink);
}

TEST_CASE("live04_gtp: destroying the engine closes its open transport, no abort") {
    Recorder sink;
    abandon<GtpEngine>(sink, parse::LineParser{}, RequestEncoder{silentScript});
    checkClosedSearch(sink);
}

TEST_CASE("live04_katagomo: destroying the engine closes its open transport, no abort") {
    Recorder sink;
    abandon<KataGomoEngine>(sink, parse::LineParser{}, RequestEncoder{silentScript});
    checkClosedSearch(sink);
}

TEST_CASE("live04_unopened: an engine never opened leaves its transport usable") {
    ProcessTransport t(silentFake());
    { const GomocupEngine engine(t); }
    GomocupEngine second(t);
    CHECK(second.open());
}
#endif
