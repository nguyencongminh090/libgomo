#include <doctest.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/transport/pump_transport.hpp"

using namespace gomo;

namespace {

struct Recorder final : TransportListener {
    std::vector<std::string> lines;
    std::vector<CloseReason> closed;
    void                     onLine(std::string_view line) override { lines.emplace_back(line); }
    void                     onClosed(CloseReason reason) override { closed.push_back(reason); }
};

// Number of threads of this process (Linux); 0 where /proc is missing.
std::size_t threadCount() {
    std::error_code ec;
    std::size_t     n = 0;
    for (const auto& e : std::filesystem::directory_iterator("/proc/self/task", ec)) {
        (void)e;
        ++n;
    }
    return n;
}

// A scripted engine: answers each written line the way a single-thread build would, at once.
struct FakeEngine {
    PumpTransport*           pump{nullptr};
    std::vector<std::string> written;

    std::expected<void, TransportError> receive(std::string_view line) {
        written.emplace_back(line);
        if (line.starts_with("START")) pump->feed("OK");
        if (line == "BEGIN") pump->feed("7,7");
        return {};
    }
};

struct SearchAgain final : EventSink {
    GomocupEngine*           engine{nullptr};
    int                      remaining{1};
    std::vector<SearchEvent> events;
    bool                     refused{false};

    void onEvent(const SearchEvent& event) override {
        events.push_back(event);
        if (!isTerminal(event) || remaining-- <= 0) return;
        auto empty = Position::create(15, 15);
        // Called from inside pump(): the case that waited on its own write lock before.
        if (!engine->startSearch(*empty, Limits{}, *this)) refused = true;
    }
};

}  // namespace

TEST_CASE("wkr02_order: fed lines reach the listener only on pump(), in order") {
    Recorder                 r;  // declared first: the listener outlives the transport
    std::vector<std::string> sent;
    PumpTransport*           self = nullptr;
    PumpTransport            t{[&](std::string_view line) -> std::expected<void, TransportError> {
        sent.emplace_back(line);
        self->feed("A");  // the engine answers inside the write
        self->feed("B");
        return {};
    }};
    self = &t;

    t.feed("early");  // before start(): kept
    REQUIRE(t.start(r));
    CHECK(r.lines.empty());

    REQUIRE(t.writeLine("PING"));
    CHECK(r.lines.empty());  // never inside writeLine
    CHECK(t.pending() == 3);

    CHECK(t.pump() == 3);
    CHECK(r.lines == std::vector<std::string>{"early", "A", "B"});
    CHECK(t.pump() == 0);
    CHECK(sent == std::vector<std::string>{"PING"});
}

TEST_CASE("wkr02_order: writeLine and writeLines refuse bad input like the other transports") {
    Recorder      r;
    int           calls = 0;
    PumpTransport t{[&](std::string_view) -> std::expected<void, TransportError> {
        ++calls;
        return {};
    }};
    CHECK(t.writeLine("x").error() == TransportError::NotStarted);
    REQUIRE(t.start(r));
    CHECK(t.start(r).error() == TransportError::AlreadyStarted);
    CHECK(t.writeLine("a\nb").error() == TransportError::InvalidLine);

    std::vector<std::string_view> unit{"one", "bad\n", "three"};
    CHECK(t.writeLines(unit).error() == TransportError::InvalidLine);
    CHECK(calls == 0);  // a unit with a bad line sends nothing

    std::vector<std::string_view> good{"one", "two"};
    CHECK(t.writeLines(good));
    CHECK(calls == 2);
}

TEST_CASE("wkr02_order: close drops queued lines and reports Requested once") {
    Recorder      r;
    PumpTransport t{[](std::string_view) -> std::expected<void, TransportError> { return {}; }};
    REQUIRE(t.start(r));
    t.feed("lost");
    t.close();
    t.close();
    CHECK(r.closed == std::vector<CloseReason>{CloseReason::Requested});
    CHECK(t.pump() == 0);
    t.feed("ignored");
    CHECK(t.pending() == 0);
    CHECK(r.lines.empty());
    CHECK(t.writeLine("x").error() == TransportError::Closed);
}

TEST_CASE("wkr02_order: the end of the engine output is reported after the queued lines") {
    Recorder      r;
    PumpTransport t{[](std::string_view) -> std::expected<void, TransportError> { return {}; }};
    REQUIRE(t.start(r));
    t.feed("last");
    t.feedClosed();
    CHECK(r.closed.empty());
    t.pump();
    CHECK(r.lines == std::vector<std::string>{"last"});
    CHECK(r.closed == std::vector<CloseReason>{CloseReason::Eof});
    t.close();  // already ended: no second report
    CHECK(r.closed.size() == 1);
}

TEST_CASE("wkr02_pump: a sink that writes from a callback gets its answer on the same pump") {
    struct Echo final : TransportListener {
        PumpTransport*           t{nullptr};
        std::vector<std::string> lines;
        void                     onLine(std::string_view line) override {
            lines.emplace_back(line);
            if (line == "hello") REQUIRE(t->writeLine("ping"));  // reentrant write
            if (line == "pong") CHECK(t->pump() == 0);  // reentrant pump is a no-op
        }
        void onClosed(CloseReason) override {}
    } echo;  // declared before the transport: the listener outlives it
    PumpTransport* self = nullptr;
    PumpTransport  t{[&](std::string_view line) -> std::expected<void, TransportError> {
        if (line == "ping") self->feed("pong");
        return {};
    }};
    self = &t;

    echo.t = &t;
    REQUIRE(t.start(echo));
    t.feed("hello");
    CHECK(t.pump() == 2);
    CHECK(echo.lines == std::vector<std::string>{"hello", "pong"});
}

TEST_CASE("wkr02_pump: a sink calls startSearch from a callback, no deadlock, no thread") {
    const std::size_t threadsBefore = threadCount();

    FakeEngine    fake;
    PumpTransport t{[&](std::string_view line) { return fake.receive(line); }};
    fake.pump = &t;
    {
        SearchAgain   sink;  // before the engine: its destructor may still report to the sink
        GomocupEngine engine{t};
        REQUIRE(engine.open());
        sink.engine    = &engine;
        sink.remaining = 1;

        auto empty = Position::create(15, 15);
        REQUIRE(empty);
        REQUIRE(engine.startSearch(*empty, Limits{}, sink));
        CHECK(sink.events.empty());  // nothing before the host pumps

        t.pump();  // best move -> sink starts a second search -> its answer, same pump
        CHECK_FALSE(sink.refused);
        int moves = 0;
        for (const auto& e : sink.events) {
            if (std::holds_alternative<BestMoveEvent>(e)) ++moves;
        }
        CHECK(moves == 2);
        CHECK(threadCount() == threadsBefore);
    }
}
