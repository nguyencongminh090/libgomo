// Example: start a search with no time limit, stop it at the first progress report or after
// 500 ms, whichever comes first, and print the move the engine answers with.
// Usage: gomo_example_stop <engine> [engine args...]
// Walkthrough: docs/guide/developer-guide.tex, "An asynchronous search with a custom sink"
// and "The engine port" (sec:port) for the stop() contract.
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/process/process_transport.hpp"

using namespace gomo;
using namespace std::chrono_literals;

namespace {

// Remembers whether progress was seen and how the search ended; the waits run on main's thread.
// It keeps only the move or the error text: the program needs no more of the terminal event.
class StopSink final : public EventSink {
  public:
    // Runs on the transport's reader thread: record, wake main, return at once.
    void onEvent(const SearchEvent& event) override {
        std::lock_guard lock(mutex_);
        if (std::holds_alternative<InfoEvent>(event)) {
            sawInfo_ = true;
        } else if (isTerminal(event)) {
            ended_ = true;
            if (const auto* best = std::get_if<BestMoveEvent>(&event)) best_ = best->coord;
            if (const auto* error = std::get_if<ErrorEvent>(&event)) error_ = error->message;
        }
        cv_.notify_all();
    }

    // Waits up to `limit` for the first InfoEvent or the end of the search. Many engines print
    // no progress by default (Rapfi only after YXSHOWINFO), hence the limit.
    void waitForProgress(std::chrono::milliseconds limit) {
        std::unique_lock lock(mutex_);
        cv_.wait_for(lock, limit, [&] { return sawInfo_ || ended_; });
    }

    // Waits for the terminal event; returns the best move, or empty for any other ending.
    std::optional<Coord> waitForEnd() {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [&] { return ended_; });
        if (!best_ && !error_.empty()) std::fprintf(stderr, "engine error: %s\n", error_.c_str());
        return best_;
    }

  private:
    std::mutex              mutex_;
    std::condition_variable cv_;
    bool                    sawInfo_{false};
    bool                    ended_{false};
    std::optional<Coord>    best_;
    std::string             error_;
};

int stopOnce(EnginePort& engine, StopSink& sink) {
    // A few stones, so the engine has to think (an empty board is answered at once).
    auto position = Position::create(15, 15);
    if (!position || !position->play({7, 7}) || !position->play({8, 7}) ||
        !position->play({7, 8})) {
        return 1;
    }

    // Empty Limits: the engine may think until it is told to stop.
    if (auto started = engine.startSearch(*position, Limits{}, sink); !started) {
        std::fprintf(stderr, "search refused: %d\n", static_cast<int>(started.error()));
        return 1;
    }
    sink.waitForProgress(500ms);
    std::printf("stopping\n");
    engine.stop();  // Gomocup: YXSTOP; the engine still answers with a move

    const std::optional<Coord> best = sink.waitForEnd();
    if (!best) return 1;
    std::printf("stopped, best move %d,%d\n", best->x, best->y);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <engine> [engine args...]\n", argv[0]);
        return 2;
    }
    ProcessTransport transport{ProcessOptions{
        .program = argv[1], .args = std::vector<std::string>(argv + 2, argv + argc)}};
    GomocupEngine    engine{transport};
    StopSink         sink;  // destroyed before the engine; transport.close() ends delivery first

    const int rc = engine.open() ? stopOnce(engine, sink) : 1;
    transport.close();
    return rc;
}
