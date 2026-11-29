// CLI-25: headless batch mode (--batch / --script, plain text and --json JSONL) running Session
// without FTXUI, waiting deterministically for async commands, and exiting non-zero on error/crash.
#include <doctest.h>

#include <chrono>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/batch_runner.hpp"
#include "core/cli_args.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "wiring/engine_stack.hpp"

using namespace std::chrono_literals;
using gomo::cli::BatchOptions;
using gomo::cli::BatchResult;
using gomo::cli::BatchSignal;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::parseArgs;
using gomo::cli::runBatch;
using gomo::cli::Session;

namespace {

Game makeGame() {
    auto created = Game::create();
    REQUIRE(created);
    return std::move(*created);
}

gomo::cli::EngineFactory fakeEngine(std::vector<std::string> args = {}) {
    gomo::cli::EngineStackOptions options;
    options.process.program = GOMO_FAKE_GOMOCUP;
    options.process.args    = std::move(args);
    return gomo::cli::gomocupFactory(std::move(options));
}

}  // namespace

TEST_CASE("cli25_args: --batch, --script, and --json parse and validate combinations") {
    const std::vector<std::string_view> batchArgs = {"-e", "e", "--batch"};
    auto                                b         = parseArgs(batchArgs);
    REQUIRE(b);
    CHECK(b->batch);
    CHECK_FALSE(b->json);
    CHECK_FALSE(b->scriptFile.has_value());

    const std::vector<std::string_view> scriptJson = {"-e", "e", "--script", "s.gomo", "--json"};
    auto                                sj         = parseArgs(scriptJson);
    REQUIRE(sj);
    CHECK_FALSE(sj->batch);
    CHECK(sj->scriptFile == std::optional<std::string>{"s.gomo"});
    CHECK(sj->json);

    // --batch and --script together are rejected.
    const std::vector<std::string_view> both = {"-e", "e", "--batch", "--script", "s.gomo"};
    CHECK_FALSE(parseArgs(both).has_value());

    // --json without --batch or --script is rejected.
    const std::vector<std::string_view> jsonOnly = {"-e", "e", "--json"};
    CHECK_FALSE(parseArgs(jsonOnly).has_value());
}

TEST_CASE("cli25_plain: plain-text batch mode runs moves, search, and analyze synchronously") {
    BatchSignal signal;
    EventQueue  queue{[&signal] { signal.notify(); }};
    Session     session(makeGame(), queue, fakeEngine({"--analyze-check"}));
    REQUIRE(session.start());

    std::vector<std::string> out;
    const std::string_view   script = "# comment line\n"
                                      "play h8\n"
                                      "go\n"
                                      "play best\n"
                                      "analyze h9 i9\n"
                                      "quit\n";
    const BatchResult        res    = runBatch(
        session, script, BatchOptions{.json = false},
        [&out](std::string_view line) { out.emplace_back(line); },
        [&signal] { signal.wait(50ms); });
    CHECK(res.exitCode == 0);
    REQUIRE(out.size() >= 5);
    CHECK(out[0] == "ok");
    CHECK(out[1].starts_with("bestmove "));
    CHECK(out[2] == "ok");
    CHECK(out[3].starts_with("analysis "));
    CHECK(out.back() == "ok");
    CHECK(session.game().ply() == 2);
}

TEST_CASE("cli25_json: --json batch mode emits valid JSONL for commands and search results") {
    BatchSignal signal;
    EventQueue  queue{[&signal] { signal.notify(); }};
    Session     session(makeGame(), queue, fakeEngine());
    REQUIRE(session.start());

    std::vector<std::string> out;
    const BatchResult        res = runBatch(
        session, "play h8\ngo\n", BatchOptions{.json = true},
        [&out](std::string_view line) { out.emplace_back(line); },
        [&signal] { signal.wait(50ms); });
    CHECK(res.exitCode == 0);
    REQUIRE(out.size() == 2);
    CHECK(out[0] == R"({"type":"ok","command":"play h8"})");
    CHECK(out[1].starts_with(R"({"type":"bestmove","move":")"));
    CHECK(out[1].ends_with("}"));
}

TEST_CASE("cli25_errors: parse error and engine crash exit non-zero without hanging") {
    // 1. Parse error exits non-zero and emits error JSONL.
    {
        BatchSignal signal;
        EventQueue  queue{[&signal] { signal.notify(); }};
        Session     session(makeGame(), queue, fakeEngine());
        REQUIRE(session.start());

        std::vector<std::string> out;
        const BatchResult        res = runBatch(
            session, "notacommand\n", BatchOptions{.json = true},
            [&out](std::string_view line) { out.emplace_back(line); },
            [&signal] { signal.wait(50ms); });
        CHECK(res.exitCode != 0);
        REQUIRE(out.size() == 1);
        CHECK(out[0].starts_with(R"({"type":"error","message":")"));
    }

    // 2. Engine crash mid-search exits non-zero cleanly (no infinite wait).
    {
        BatchSignal signal;
        EventQueue  queue{[&signal] { signal.notify(); }};
        Session     session(makeGame(), queue, fakeEngine({"--die-on-search", "2"}));
        REQUIRE(session.start());

        std::vector<std::string> out;
        const BatchResult        res = runBatch(
            session, "go\nplay h8\n", BatchOptions{.json = false},
            [&out](std::string_view line) { out.emplace_back(line); },
            [&signal] { signal.wait(50ms); });
        CHECK(res.exitCode != 0);
        REQUIRE(out.size() == 1);
        CHECK(out[0].starts_with("error: engine closed"));
        CHECK(session.game().ply() == 0);  // stopped before `play h8`
    }
}
