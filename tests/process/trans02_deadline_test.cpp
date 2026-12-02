// TRANS-02: the search deadline must fire while a write to the child's stdin is blocked.
#include <doctest.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "gomo/engine/deadline_engine.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/process/process_transport.hpp"

using namespace gomo;
using namespace std::chrono_literals;

namespace {

struct Terminal final : EventSink {
    void onEvent(const SearchEvent& e) override {
        if (!isTerminal(e)) return;
        std::lock_guard lock(m);
        events.push_back(e);
        cv.notify_all();
    }
    bool wait(std::chrono::milliseconds t) {
        std::unique_lock lock(m);
        return cv.wait_for(lock, t, [&] { return !events.empty(); });
    }
    std::mutex               m;
    std::condition_variable  cv;
    std::vector<SearchEvent> events;
};

ProcessOptions deafChild() {
    ProcessOptions o;
    o.program = "/bin/sh";
    o.args    = {"-c", "exec sleep 5"};  // never reads stdin
    return o;
}

// Runs one search whose request cannot fit the pipe, and checks the deadline ends it.
void runBlockedSearch(RequestEncoder encoder, const Position& position) {
    ProcessTransport transport(deafChild());
    GomocupEngine    gomocup(transport, {}, std::move(encoder));
    REQUIRE(gomocup.open());
    DeadlineEngine engine(gomocup, {.grace = 50ms});
    Terminal       sink;
    Limits         limits;
    limits.turnTime = 50ms;

    // startSearch blocks in the write; it returns only once the transport is closed below.
    std::thread starter([&] { (void)engine.startSearch(position, limits, sink); });
    const bool  ended = sink.wait(3s);
    CHECK(ended);
    if (ended) { CHECK(std::holds_alternative<ErrorEvent>(sink.events.front())); }
    transport.close();  // frees the blocked write
    starter.join();
}

}  // namespace

TEST_CASE("trans02_full_pipe: a request line of 2 MiB") {
    auto position = Position::create(15, 15);
    REQUIRE(position);
    runBlockedSearch(
        [](const SearchRequest&) -> EncodedRequest {
            return std::vector<std::string>{std::string(2U << 20, 'x')};
        },
        *position);
}

TEST_CASE("trans02_full_pipe: the default encoder on a large board") {
    auto position = Position::create(256, 256);
    REQUIRE(position);
    for (int row = 0; row < 128; ++row) {
        for (int col = 0; col < 256; ++col) REQUIRE(position->play({col, row}));
    }
    runBlockedSearch(RequestEncoder{}, *position);
}
