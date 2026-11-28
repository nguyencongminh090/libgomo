// CLI-04: the event queue between the engine threads and the UI thread (planning thread model).
#include <doctest.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "core/event_queue.hpp"

using gomo::cli::Closed;
using gomo::cli::EngineEvent;
using gomo::cli::EventQueue;
using gomo::cli::Generation;
using gomo::cli::LineDirection;
using gomo::cli::LineKind;
using gomo::cli::QueueItem;
using gomo::cli::RawLine;

namespace {

RawLine received(Generation generation, std::string text) {
    return RawLine{generation, LineDirection::Received, std::move(text), LineKind::Unparsed};
}

std::string textOf(const QueueItem& item) {
    const auto* line = std::get_if<RawLine>(&item);
    REQUIRE(line != nullptr);
    return line->text;
}

}  // namespace

TEST_CASE("cli04_kind: every search event maps to its console kind") {
    using gomo::cli::lineKind;
    CHECK(lineKind(gomo::InfoEvent{}) == LineKind::Info);
    CHECK(lineKind(gomo::BestMoveEvent{}) == LineKind::BestMove);
    CHECK(lineKind(gomo::SwapEvent{}) == LineKind::BestMove);
    CHECK(lineKind(gomo::PassEvent{}) == LineKind::BestMove);
    CHECK(lineKind(gomo::ResignEvent{}) == LineKind::BestMove);
    CHECK(lineKind(gomo::ErrorEvent{"x"}) == LineKind::Error);
    CHECK(lineKind(gomo::MessageEvent{"x"}) == LineKind::Message);
    CHECK(lineKind(gomo::UnparsedEvent{"x"}) == LineKind::Unparsed);
    CHECK(lineKind(gomo::CustomEvent{"about", {}}) == LineKind::Custom);
}

TEST_CASE("cli04_queue: drain returns every item in push order and empties the queue") {
    EventQueue queue;
    queue.push(received(0, "a"));
    queue.push(EngineEvent{0, 7, gomo::MessageEvent{"m"}});
    queue.push(Closed{0, gomo::CloseReason::Eof, 3});

    auto items = queue.drain();
    REQUIRE(items.size() == 3);
    CHECK(textOf(items[0]) == "a");
    REQUIRE(std::holds_alternative<EngineEvent>(items[1]));
    CHECK(std::get<EngineEvent>(items[1]).requestId == 7);
    REQUIRE(std::holds_alternative<Closed>(items[2]));
    CHECK(std::get<Closed>(items[2]).exitStatus == 3);
    CHECK(queue.drain().empty());
}

TEST_CASE("cli04_queue: concurrent producers keep their own order and lose nothing") {
    constexpr int kProducers = 4;
    constexpr int kPerThread = 500;

    std::mutex              mutex;
    std::condition_variable cv;
    bool                    woken = false;
    EventQueue              queue([&] {
        {
            std::scoped_lock lock(mutex);
            woken = true;
        }
        cv.notify_one();
    });

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&queue, p] {
            for (int k = 0; k < kPerThread; ++k) {
                queue.push(EngineEvent{0, static_cast<std::uint64_t>(p),
                                       gomo::MessageEvent{std::to_string(k)}});
            }
        });
    }

    // The UI thread: waits for a wake, drains everything, repeats until all items arrived.
    std::vector<int> next(kProducers, 0);
    int              total = 0;
    while (total < kProducers * kPerThread) {
        {
            std::unique_lock lock(mutex);
            cv.wait(lock, [&] { return woken; });
            woken = false;
        }
        for (const QueueItem& item : queue.drain()) {
            const auto& event = std::get<EngineEvent>(item);
            const auto  p     = static_cast<int>(event.requestId);
            CHECK(std::get<gomo::MessageEvent>(event.event).text == std::to_string(next[p]));
            ++next[p];
            ++total;
        }
    }
    for (auto& t : producers) t.join();
    CHECK(total == kProducers * kPerThread);
    CHECK(queue.drain().empty());
}

TEST_CASE("cli04_wake: wake fires only when a push makes the queue non-empty") {
    int        wakes = 0;
    EventQueue queue([&] { ++wakes; });
    queue.push(received(0, "a"));
    queue.push(received(0, "b"));
    CHECK(wakes == 1);
    CHECK(queue.drain().size() == 2);
    queue.push(received(0, "c"));  // a push after a drain wakes again
    CHECK(wakes == 2);
}

TEST_CASE("cli04_wake: an empty wake callback is never called") {
    EventQueue queue;
    queue.push(received(0, "a"));
    CHECK(queue.drain().size() == 1);
}

TEST_CASE("cli04_wake: wake runs outside the lock, so it may drain and push") {
    // With wake under the (non-recursive) queue mutex, either call below would deadlock.
    EventQueue*              self = nullptr;
    std::vector<std::string> seen;
    int                      wakes = 0;
    EventQueue               queue([&] {
        ++wakes;
        for (const QueueItem& item : self->drain()) seen.push_back(textOf(item));
        if (wakes == 1) self->push(received(0, "from-wake"));  // re-wakes once, then stops
        (void)self->generation();
    });
    self = &queue;

    queue.push(received(0, "first"));
    CHECK(wakes == 2);
    CHECK(seen == std::vector<std::string>{"first", "from-wake"});
    CHECK(queue.drain().empty());
}

TEST_CASE("cli04_gen: drain drops items of an older generation, also ones pushed late") {
    EventQueue queue;
    CHECK(queue.generation() == 0);
    queue.push(received(0, "old-queued"));

    const Generation next = queue.nextGeneration();
    CHECK(next == 1);
    CHECK(queue.generation() == 1);
    queue.push(received(0, "old-late"));  // a late line of the closed stack
    queue.push(received(1, "new"));
    queue.push(Closed{0, gomo::CloseReason::Requested, {}});

    auto items = queue.drain();
    REQUIRE(items.size() == 1);
    CHECK(textOf(items[0]) == "new");
    CHECK(gomo::cli::generationOf(items[0]) == 1);
}
