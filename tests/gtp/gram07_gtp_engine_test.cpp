// GRAM-07: GtpEngine reads replies through the GTP reply frame; these cases pin the reply-text
// invariants the port from hand-rolled framing could break.
#include <doctest.h>

#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "gomo/gtp/gtp_engine.hpp"
#include "gomo/parse/gtp_parser.hpp"

using namespace gomo;

namespace {

/// Records what the adapter writes; the test plays the engine by calling say()/closeNow().
class FakeTransport final : public Transport {
  public:
    std::expected<void, TransportError> start(TransportListener& l) override {
        listener = &l;
        return {};
    }
    std::expected<void, TransportError> writeLine(std::string_view line) override {
        std::lock_guard lock(m);
        if (failWrites) return std::unexpected(TransportError::Closed);
        written.emplace_back(line);
        if (onWrite) onWrite(std::string{line});
        if (failWrites) return std::unexpected(TransportError::Closed);
        return {};
    }
    void close() override {}
    void say(std::string_view l) { listener->onLine(l); }
    /// One complete reply: header line, then the blank terminator.
    void reply(std::string_view header) {
        say(header);
        say("");
    }
    void                     closeNow() { listener->onClosed(CloseReason::Eof); }
    std::vector<std::string> lines() {
        std::lock_guard lock(m);
        return written;
    }

    std::mutex                              m;
    std::vector<std::string>                written;
    TransportListener*                      listener = nullptr;
    std::function<void(const std::string&)> onWrite;  // runs under the lock, after recording
    bool                                    failWrites = false;
};

struct Collect final : EventSink {
    void                     onEvent(const SearchEvent& e) override { events.push_back(e); }
    std::vector<SearchEvent> events;
};

Position twoMoves(int w = 15, int h = 15) {
    auto p = Position::create(w, h);
    REQUIRE(p);
    REQUIRE(p->play({7, 7}));  // H8
    REQUIRE(p->play({6, 8}));  // G7
    return *p;
}

struct Rig {
    FakeTransport t;
    GtpEngine     e{t};
    Collect       sink;
    Rig() { REQUIRE(e.open()); }
    /// Answers every setup command of the first search with "=<id>" and returns the genmove id.
    int ackSetup(int lastId) {
        for (int id = 1; id < lastId; ++id) t.reply("=" + std::to_string(id));
        return lastId;
    }
};

using Events = std::vector<SearchEvent>;

}  // namespace

TEST_CASE("gram07_engine_reply: a raw reply's body lines are joined as before") {
    Rig r;
    // Both raw commands go before the search, so the two id-less replies take the two raw
    // entries and not a setup entry.
    REQUIRE(r.e.sendRaw("name"));
    REQUIRE(r.e.sendRaw("list_commands"));
    REQUIRE(r.e.startSearch(twoMoves(), {}, r.sink));
    r.t.say("=");  // an empty header body: no `\n` before the first body line
    r.t.say("a");
    r.t.say("b");
    r.t.say("");
    r.t.say("= first");
    r.t.say("second");
    r.t.say("");
    r.ackSetup(6);
    r.t.reply("=6 K10");
    CHECK(r.sink.events == Events{MessageEvent{"= a\nb"}, MessageEvent{"= first\nsecond"},
                                  BestMoveEvent{Coord{9, 5}}});
}

TEST_CASE("gram07_engine_body: only the empty line closes; a header-looking line is body") {
    SUBCASE("a line of blanks is body") {
        Rig r;
        REQUIRE(r.e.startSearch(twoMoves(), {}, r.sink));
        r.ackSetup(6);
        r.t.say("=6 K10");
        r.t.say(" ");
        CHECK(r.sink.events.empty());
        r.t.say("");  // the reply text is `K10\n `, which the vertex parser trims
        CHECK(r.sink.events == Events{BestMoveEvent{Coord{9, 5}}});
    }
    SUBCASE("a header inside an open reply is body") {
        Rig r;
        REQUIRE(r.e.startSearch(twoMoves(), {}, r.sink));
        r.t.say("=1");
        r.t.say("=2 inside");  // body of reply 1, not the reply to command 2
        r.t.say("");
        for (int id = 2; id < 6; ++id) r.t.reply("=" + std::to_string(id));
        r.t.reply("=6 K10");
        CHECK(r.sink.events == Events{BestMoveEvent{Coord{9, 5}}});
    }
}

TEST_CASE("gram07_engine_parser: a body line the custom parser consumes stays out of the reply") {
    auto parser = [](std::string_view l) -> SearchEvent {
        if (l == "extra") return CustomEvent{"extra", {}};
        return UnparsedEvent{std::string{l}};
    };
    FakeTransport t;
    GtpEngine     e{t, parser};
    Collect       sink;
    REQUIRE(e.open());
    REQUIRE(e.startSearch(twoMoves(), {}, sink));
    for (int id = 1; id < 6; ++id) t.reply("=" + std::to_string(id));
    t.say("=6 K10");
    t.say("extra");  // fed to the frame, the text `K10\nextra` would be an unreadable move
    t.say("");
    CHECK(sink.events == Events{CustomEvent{"extra", {}}, BestMoveEvent{Coord{9, 5}}});
}

TEST_CASE("gram07_engine_analysis: info lines of the move reply are events, other info lines "
          "are reply text") {
    const std::string info = "info move H8 visits 2 order 0 pv H8";
    SUBCASE("analyze mode: inside a setup reply an info line is body") {
        Rig r;
        r.e.setAnalyze(std::chrono::milliseconds{500});
        REQUIRE(r.e.startSearch(twoMoves(), Limits{}, r.sink));
        r.t.say("=1");
        r.t.say(info);
        r.t.say("");
        CHECK(r.sink.events.empty());
        for (int id = 2; id < 6; ++id) r.t.reply("=" + std::to_string(id));
        r.t.say("=6");
        r.t.say("play H9");
        r.t.say(info);  // after `play`: still an event, not reply text
        r.t.say("");
        SearchEvent expected                     = parse::parseGtpAnalyzeLine(info, 15, 15);
        std::get<InfoEvent>(expected).sideToMove = Side::Black;
        CHECK(r.sink.events == Events{expected, BestMoveEvent{Coord{7, 6}}});
        REQUIRE(r.sink.events.size() == 2);
        CHECK(std::holds_alternative<InfoEvent>(r.sink.events[0]));
    }
    SUBCASE("genmove: an info line in the move reply is reply text") {
        Rig r;
        REQUIRE(r.e.startSearch(twoMoves(), {}, r.sink));
        r.ackSetup(6);
        r.t.say("=6 K10");
        r.t.say("info move H8 visits 1 order 0 pv H8");
        r.t.say("");
        CHECK(r.sink.events ==
              Events{ErrorEvent{
                  "engine returned an unreadable move: K10\ninfo move H8 visits 1 order 0 pv H8"}});
    }
}
