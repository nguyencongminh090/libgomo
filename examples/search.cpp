// Example: run one Gomocup search against an engine binary and print the best move.
// Usage: gomo_example_search <engine> [engine args...]
// Walkthrough: docs/guide/developer-guide.tex, "A blocking search with a deadline"
// (sec:howto-search). This program has no deadline; see deadline.cpp for one.
#include <chrono>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "gomo/engine/blocking_search.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/process/process_transport.hpp"

using namespace gomo;
using namespace std::chrono_literals;

namespace {

// Black 7,7 and White 8,7 on a 15x15 board, Black to move.
int searchOnce(EnginePort& engine) {
    auto position = Position::create(15, 15);
    if (!position || !position->play({7, 7}) || !position->play({8, 7})) return 1;

    // Blocks until the terminal event; an engine that never answers would hang here.
    auto outcome = search(engine, *position, Limits{.turnTime = 1000ms});
    if (!outcome) {
        std::fprintf(stderr, "search refused: %d\n", static_cast<int>(outcome.error()));
        return 1;
    }
    for (const InfoEvent& info : outcome->info) {
        if (info.depth) std::printf("depth %d\n", *info.depth);
    }
    if (const auto* best = std::get_if<BestMoveEvent>(&outcome->terminal)) {
        std::printf("best move %d,%d\n", best->coord.x, best->coord.y);
        return 0;
    }
    if (const auto* error = std::get_if<ErrorEvent>(&outcome->terminal)) {
        std::fprintf(stderr, "engine error: %s\n", error->message.c_str());
    }
    return 1;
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

    const int rc = engine.open() ? searchOnce(engine) : 1;
    transport.close();  // ends the child and the reader thread before the engine is destroyed
    return rc;
}
