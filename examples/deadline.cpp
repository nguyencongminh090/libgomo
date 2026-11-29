// Example: give a Gomocup engine a search deadline by wrapping it in DeadlineEngine. An engine
// that answers in time gives its move; one that does not gives ErrorEvent "engine did not
// answer" after turnTime plus two grace periods.
// Usage: gomo_example_deadline <engine> [engine args...]
// Walkthrough: docs/guide/developer-guide.tex, "A blocking search with a deadline"
// (sec:howto-search) and "Why deadlines live in a decorator" (sec:why-deadline).
#include <chrono>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "gomo/engine/blocking_search.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/process/process_transport.hpp"

using namespace gomo;
using namespace std::chrono_literals;

namespace {

int searchWithDeadline(EnginePort& engine) {
    auto position = Position::create(15, 15);
    if (!position || !position->play({7, 7})) return 1;

    // Deadline: 500 ms turn + 300 ms grace, then stop(); 300 ms later the timeout error.
    auto outcome = search(engine, *position, Limits{.turnTime = 500ms});
    if (!outcome) {
        std::fprintf(stderr, "search refused: %d\n", static_cast<int>(outcome.error()));
        return 1;
    }
    if (const auto* best = std::get_if<BestMoveEvent>(&outcome->terminal)) {
        std::printf("best move %d,%d\n", best->coord.x, best->coord.y);
    } else if (const auto* error = std::get_if<ErrorEvent>(&outcome->terminal)) {
        std::printf("engine error: %s\n", error->message.c_str());
    }
    return 0;  // either way the search ended on time
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <engine> [engine args...]\n", argv[0]);
        return 2;
    }
    ProcessTransport transport{ProcessOptions{
        .program = argv[1], .args = std::vector<std::string>(argv + 2, argv + argc)}};
    GomocupEngine    gomocup{transport};
    DeadlineEngine   engine{gomocup, DeadlineEngine::Options{.grace = 300ms}};

    // open() belongs to the adapter, not to the EnginePort the decorator implements.
    const int rc = gomocup.open() ? searchWithDeadline(engine) : 1;
    // Close before the locals are destroyed (reverse order): the decorator goes first and must
    // not receive events from the reader thread after that.
    transport.close();
    return rc;
}
