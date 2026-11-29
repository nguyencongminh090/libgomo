// CLI-18: protocol-neutral analysis unsupported text, inline :rule validation via
// ProtocolCommands::supports(Rules), and injected FileIo callbacks in tui::Shell.
#include <doctest.h>

#include <chrono>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/protocol.hpp"
#include "core/session.hpp"
#include "core/view_models.hpp"
#include "tui/shell.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace std::chrono_literals;
using gomo::BoardRule;
using gomo::OpeningRule;
using gomo::Rules;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::GomocupProtocol;
using gomo::cli::Load;
using gomo::cli::Save;
using gomo::cli::Session;
using gomo::cli::SessionState;
using gomo::cli::tui::FileIo;
using gomo::cli::tui::Shell;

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

bool waitIdle(Session& session) {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline) {
        (void)session.processEvents();
        if (std::holds_alternative<SessionState::Idle>(session.state())) return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

}  // namespace

TEST_CASE("cli18_neutral: analysis unsupported status and error are protocol-neutral") {
    EventQueue queue;
    Session    session(makeGame(), queue, fakeEngine({"--v3"}));
    REQUIRE(session.start());
    auto action = gomo::cli::parseCommand("analyze h8");
    REQUIRE(action);
    REQUIRE(session.handle(*action));
    REQUIRE(waitIdle(session));
    const auto view = gomo::cli::makeAnalysisView(session, std::nullopt);
    CHECK(view.status == "analysis unsupported");
    CHECK(view.status.find("YXANALZ") == std::string::npos);
    REQUIRE(session.lastError().has_value());
    CHECK(*session.lastError() == "analysis unsupported by the engine");
    CHECK(session.lastError()->find("YXANALZ") == std::string::npos);
}

TEST_CASE("cli18_supports: GomocupProtocol::supports validates rules inline on :rule") {
    GomocupProtocol protocol;
    CHECK(
        protocol.supports(Rules{.board = BoardRule::Freestyle, .opening = OpeningRule::FreeOpen}));
    CHECK(protocol.supports(Rules{.board = BoardRule::Standard, .opening = OpeningRule::FreeOpen}));
    CHECK(protocol.supports(Rules{.board = BoardRule::Renju, .opening = OpeningRule::FreeOpen}));
    CHECK(protocol.supports(Rules{.board = BoardRule::Freestyle, .opening = OpeningRule::Swap1}));
    CHECK(protocol.supports(Rules{.board = BoardRule::Freestyle, .opening = OpeningRule::Swap2}));
    Rules withExt{.board = BoardRule::Renju, .opening = OpeningRule::FreeOpen};
    withExt.extensions.emplace("caro", true);
    CHECK(protocol.supports(withExt));
    // Standard+Swap1 and Renju+Swap2 have no Gomocup rule id.
    CHECK_FALSE(
        protocol.supports(Rules{.board = BoardRule::Standard, .opening = OpeningRule::Swap1}));
    CHECK_FALSE(protocol.supports(Rules{.board = BoardRule::Renju, .opening = OpeningRule::Swap2}));

    // Against a live fake engine with custom encoder, :rule refuses unsupported combinations
    // inline instead of deferring failure until :go.
    EventQueue queue;
    Session    session(makeGame(), queue, fakeEngine());
    REQUIRE(session.start());
    const Rules before = session.game().rules();
    auto        badCmd = gomo::cli::parseCommand("rule renju opening swap2");
    REQUIRE(badCmd);
    auto refused = session.handle(*badCmd);
    CHECK_FALSE(refused.has_value());
    CHECK(session.game().rules() == before);

    // Supported rules still succeed inline.
    auto okCmd = gomo::cli::parseCommand("rule renju");
    REQUIRE(okCmd);
    auto accepted = session.handle(*okCmd);
    REQUIRE(accepted.has_value());
    CHECK(session.game().rules().board == BoardRule::Renju);
    CHECK(session.game().rules().opening == OpeningRule::FreeOpen);
}

TEST_CASE("cli18_fileio: Shell save and load use injected FileIo without touching disk") {
    EventQueue                                   queue;
    Session                                      session(makeGame(), queue, {});
    std::unordered_map<std::string, std::string> files;
    bool                                         failWrite = false;
    FileIo                                       io;
    io.read = [&files](const std::string& path) -> std::optional<std::string> {
        auto it = files.find(path);
        if (it == files.end()) return std::nullopt;
        return it->second;
    };
    io.write = [&files, &failWrite](const std::string& path, std::string_view content) -> bool {
        if (failWrite) return false;
        files[path] = std::string{content};
        return true;
    };
    Shell shell(session, [] {}, {}, std::move(io));

    auto play = gomo::cli::parseCommand("play h8");
    REQUIRE(play);
    shell.dispatch(*play);
    CHECK(session.game().ply() == 1);

    shell.dispatch(Save{"mem://game.gomo"});
    CHECK(shell.message().empty());
    CHECK(shell.notice() == "saved mem://game.gomo");
    REQUIRE(files.contains("mem://game.gomo"));

    // Reset the game and reload from the in-memory map.
    auto reset = gomo::cli::parseCommand("new");
    REQUIRE(reset);
    shell.dispatch(*reset);
    CHECK(session.game().ply() == 0);

    shell.dispatch(Load{"mem://game.gomo"});
    CHECK(shell.message().empty());
    CHECK(shell.notice() == "loaded mem://game.gomo");
    CHECK(session.game().ply() == 1);

    // Missing file reports a clean error.
    shell.dispatch(Load{"mem://missing.gomo"});
    CHECK(shell.message() == "load: cannot read mem://missing.gomo");

    // Write failure reports a clean error.
    failWrite = true;
    shell.dispatch(Save{"mem://readonly.gomo"});
    CHECK(shell.message() == "save: cannot write mem://readonly.gomo");
}
