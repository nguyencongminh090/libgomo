// Example: teach the Gomocup adapter one extra output line with parse::chainParsers, keeping the
// default parser for everything else.
// Usage: gomo_example_custom_parser <engine> [engine args...]
// The line read here, `MESSAGE VCF <x>,<y> depth <n>`, is invented for this example; the
// ctest feeds it from a fake engine (tests/fixtures/examples/vcf-line.txt).
// Walkthrough: docs/guide/developer-guide.tex, "Write your own commands, rules and board
// layouts", step 1 (sec:own).
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/parse/line_parser.hpp"
#include "gomo/process/process_transport.hpp"

using namespace gomo;
using namespace std::chrono_literals;

namespace {

// Reads `MESSAGE VCF 7,7 depth 9` into a CustomEvent. Every other line, the move line included,
// stays UnparsedEvent so chainParsers hands it to the default parser: turning a move into a
// non-terminal event would leave the search open forever.
SearchEvent parseVcfLine(std::string_view line) {
    const std::string text{line};  // sscanf needs a terminated string
    int               x = 0, y = 0, depth = 0;
    char              tail = 0;  // catches trailing text, so only the whole shape matches
    if (std::sscanf(text.c_str(), "MESSAGE VCF %d,%d depth %d %c", &x, &y, &depth, &tail) != 3) {
        return UnparsedEvent{text};
    }
    return CustomEvent{.tag    = "vcf",
                       .fields = {{"move", Coord{x, y}}, {"depth", std::int64_t{depth}}}};
}

// Prints custom events as they arrive and wakes waitDone() on the terminal event.
class PrintingSink final : public EventSink {
  public:
    // Runs on the transport's reader thread.
    void onEvent(const SearchEvent& event) override {
        if (const auto* custom = std::get_if<CustomEvent>(&event)) {
            std::printf("custom event %s:", custom->tag.c_str());
            for (const auto& [key, value] : custom->fields) {
                std::printf(" %s=%s", key.c_str(), format(value).c_str());
            }
            std::printf("\n");
        } else if (const auto* best = std::get_if<BestMoveEvent>(&event)) {
            std::printf("best move %d,%d\n", best->coord.x, best->coord.y);
        } else if (const auto* error = std::get_if<ErrorEvent>(&event)) {
            std::printf("engine error: %s\n", error->message.c_str());
        }
        if (!isTerminal(event)) return;
        std::lock_guard lock(mutex_);
        done_ = true;
        cv_.notify_all();
    }

    // Waits for the terminal event.
    void waitDone() {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [&] { return done_; });
    }

  private:
    std::mutex              mutex_;
    std::condition_variable cv_;
    bool                    done_{false};
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <engine> [engine args...]\n", argv[0]);
        return 2;
    }
    ProcessTransport transport{ProcessOptions{
        .program = argv[1], .args = std::vector<std::string>(argv + 2, argv + argc)}};
    // The custom rule is asked first; the default Gomocup parser handles what it leaves.
    GomocupEngine engine{transport, parse::chainParsers(parseVcfLine, parse::parseGomocupLine)};
    PrintingSink  sink;

    int  rc       = 1;
    auto position = Position::create(15, 15);
    if (engine.open() && position) {
        if (engine.startSearch(*position, Limits{.turnTime = 1000ms}, sink)) {
            sink.waitDone();
            rc = 0;
        }
    }
    transport.close();
    return rc;
}
