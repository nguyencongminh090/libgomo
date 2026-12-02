// WKR-01: DeadlineEngine on a ManualScheduler (no thread, no sleep) and ThreadScheduler itself.
#include <doctest.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "gomo/engine/deadline_engine.hpp"
#include "gomo/engine/manual_scheduler.hpp"
#include "gomo/engine/thread_scheduler.hpp"

using namespace gomo;
using namespace std::chrono_literals;

namespace {

class FakePort final : public EnginePort {
  public:
    bool                             supports(const Rules&) const override { return true; }
    std::expected<void, EngineError> setRules(const Rules&) override { return {}; }
    std::expected<void, EngineError> startSearch(const Position&, const Limits&,
                                                 EventSink& s) override {
        sink = &s;
        return {};
    }
    void                             stop() override { ++stops; }
    std::expected<void, EngineError> sendRaw(std::string_view) override { return {}; }

    void say(const SearchEvent& e, bool terminal) {
        auto* s = sink;
        if (terminal) sink = nullptr;
        if (s) s->onEvent(e);
    }

    EventSink* sink  = nullptr;
    int        stops = 0;
};

struct Collect final : EventSink {
    void                     onEvent(const SearchEvent& e) override { events.push_back(e); }
    std::vector<SearchEvent> events;
};

Position pos() {
    auto p = Position::create(15, 15);
    REQUIRE(p);
    REQUIRE(p->play({7, 7}));
    return *p;
}

Limits turn(std::chrono::milliseconds ms) {
    Limits l;
    l.turnTime = ms;
    return l;
}

}  // namespace

TEST_CASE("wkr01_manual: stop at turnTime+grace, timeout error one grace later, no real time") {
    FakePort        port;
    ManualScheduler clock;
    DeadlineEngine  eng{port, DeadlineEngine::Options{30ms}, clock};
    Collect         a;
    REQUIRE(eng.startSearch(pos(), turn(20ms), a));

    clock.advance(49ms);
    CHECK(port.stops == 0);
    clock.advance(1ms);  // 50 ms = turnTime + grace
    CHECK(port.stops == 1);
    CHECK(a.events.empty());
    clock.advance(29ms);
    CHECK(a.events.empty());
    clock.advance(1ms);  // one more grace
    REQUIRE(a.events.size() == 1);
    CHECK(std::get<ErrorEvent>(a.events[0]).message == "engine did not answer");

    Collect b;
    CHECK(eng.startSearch(pos(), Limits{}, b).error() == EngineError::Busy);
    port.say(BestMoveEvent{{8, 8}}, true);  // the late answer is dropped
    CHECK(a.events.size() == 1);
    CHECK(eng.startSearch(pos(), Limits{}, b));
}

TEST_CASE("wkr01_manual: an answer in time cancels the timers") {
    FakePort        port;
    ManualScheduler clock;
    DeadlineEngine  eng{port, DeadlineEngine::Options{30ms}, clock};
    Collect         a;
    REQUIRE(eng.startSearch(pos(), turn(20ms), a));
    CHECK(clock.pending() == 1);
    port.say(BestMoveEvent{{8, 8}}, true);
    CHECK(clock.pending() == 0);
    clock.advance(10s);
    CHECK(port.stops == 0);
    CHECK(a.events.size() == 1);
}

TEST_CASE("wkr01_manual: an answer between stop and the timeout cancels the second timer") {
    FakePort        port;
    ManualScheduler clock;
    DeadlineEngine  eng{port, DeadlineEngine::Options{30ms}, clock};
    Collect         a;
    REQUIRE(eng.startSearch(pos(), turn(20ms), a));
    clock.advance(50ms);
    REQUIRE(port.stops == 1);
    port.say(BestMoveEvent{{8, 8}}, true);
    clock.advance(10s);
    REQUIRE(a.events.size() == 1);
    CHECK(std::holds_alternative<BestMoveEvent>(a.events[0]));
}

TEST_CASE("wkr01_manual: no turnTime schedules nothing; a stale timer never hits a later search") {
    FakePort        port;
    ManualScheduler clock;
    DeadlineEngine  eng{port, DeadlineEngine::Options{30ms}, clock};
    Collect         a;
    REQUIRE(eng.startSearch(pos(), Limits{}, a));
    CHECK(clock.pending() == 0);
    port.say(BestMoveEvent{{8, 8}}, true);

    Collect b;
    REQUIRE(eng.startSearch(pos(), turn(20ms), b));
    port.say(BestMoveEvent{{8, 8}}, true);
    Collect c;
    REQUIRE(eng.startSearch(pos(), turn(100ms), c));
    clock.advance(60ms);  // search b's deadline would have passed
    CHECK(port.stops == 0);
}

TEST_CASE("wkr01_manual: destroying the engine cancels its timer") {
    FakePort        port;
    ManualScheduler clock;
    Collect         a;
    {
        DeadlineEngine eng{port, DeadlineEngine::Options{30ms}, clock};
        REQUIRE(eng.startSearch(pos(), turn(20ms), a));
        CHECK(clock.pending() == 1);
    }
    CHECK(clock.pending() == 0);
    clock.advance(10s);
    CHECK(a.events.empty());
}

TEST_CASE(
    "wkr01_thread: ThreadScheduler runs in order, cancels, and a blocked task holds nothing") {
    ThreadScheduler   sched;
    std::mutex        m;
    std::vector<int>  order;
    std::atomic<bool> release{false};
    std::atomic<int>  done{0};

    // The first task blocks; the later ones must still run.
    (void)sched.schedule(1ms, [&] {
        while (!release) std::this_thread::sleep_for(1ms);
    });
    (void)sched.schedule(30ms, [&] {
        std::lock_guard l(m);
        order.push_back(2);
        ++done;
    });
    (void)sched.schedule(10ms, [&] {
        std::lock_guard l(m);
        order.push_back(1);
        ++done;
    });
    const auto dropped = sched.schedule(20ms, [&] { ++done; });
    CHECK(sched.cancel(dropped));
    CHECK_FALSE(sched.cancel(dropped));
    for (int i = 0; i < 400 && done < 2; ++i) std::this_thread::sleep_for(5ms);
    CHECK(done == 2);
    {
        std::lock_guard l(m);
        CHECK(order == std::vector<int>{1, 2});
    }
    release = true;
}
