// GRAM-07: KataGomoEngine speaks Gomocup lines and has no GTP reply frame; this case pins
// today's line-based behaviour so a later framing change is deliberate.
#include <doctest.h>

#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "gomo/katagomo/katagomo_engine.hpp"

using namespace gomo;

namespace {

/// Records what the adapter writes; the test plays the engine by calling say().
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
    void                     close() override {}
    void                     say(std::string_view l) { listener->onLine(l); }
    void                     closeNow() { listener->onClosed(CloseReason::Eof); }
    std::vector<std::string> lines() {
        std::lock_guard lock(m);
        return written;
    }

    std::mutex                              m;
    std::vector<std::string>                written;
    TransportListener*                      listener = nullptr;
    std::function<void(const std::string&)> onWrite;
    // set by onWrite to fail that write and every later one
    bool failWrites = false;
};

struct Collect final : EventSink {
    void onEvent(const SearchEvent& e) override {
        std::lock_guard l(m);
        events.push_back(e);
    }
    std::vector<SearchEvent> get() {
        std::lock_guard l(m);
        return events;
    }
    std::mutex               m;
    std::vector<SearchEvent> events;
};

Position threeMoves() {
    auto p = Position::create(15, 15);
    REQUIRE(p);
    REQUIRE(p->play({7, 7}));
    REQUIRE(p->play({8, 7}));
    REQUIRE(p->play({7, 8}));
    return *p;
}

}  // namespace

TEST_CASE("gram07_kata: reply-like lines stay plain lines; KataGomo has no reply frame") {
    FakeTransport  t;
    KataGomoEngine e{t};
    Collect        sink;
    REQUIRE(e.open());
    REQUIRE(e.startSearch(threeMoves(), Limits{}, sink));
    t.say("OK");  // the reply to START: dropped
    t.say("=1");  // a GTP header elsewhere, here an unparsed line that opens nothing
    t.say("");
    t.say("? x");
    t.say("6,6");
    CHECK(sink.get() == std::vector<SearchEvent>{UnparsedEvent{"=1"}, UnparsedEvent{""},
                                                 UnparsedEvent{"? x"}, BestMoveEvent{Coord{6, 6}}});
}
