// Entry point of gomo-cli (TUI layer): parses the flags, builds the session over a Gomocup engine
// stack and runs the FTXUI loop (planning gomo-cli, "Thread model").
#include <iostream>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>

#include "core/cli_args.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/version.hpp"
#include "tui/shell.hpp"
#include "wiring/engine_stack.hpp"

int main(int argc, char** argv) {
    using namespace gomo::cli;

    const std::vector<std::string_view> words(argv + 1, argv + argc);
    auto                                config = parseArgs(words);
    if (!config) {
        std::cerr << "gomo-cli: " << config.error().text << "\n\n" << usage();
        return 2;
    }
    if (config->showHelp) {
        std::cout << usage();
        return 0;
    }
    if (config->showVersion) {
        std::cout << "gomo-cli " << version() << '\n';
        return 0;
    }

    auto game = Game::create(config->board, config->rules);
    if (!game) {
        std::cerr << "gomo-cli: " << game.error().text << '\n';
        return 2;
    }
    game->setLimits(gomo::Limits{.turnTime = config->turnTime});

    // Declaration order is the teardown contract: the session (and its engine threads) goes
    // before the queue whose wake it may still fire, and the queue before the screen that wake
    // posts to. The wake only posts; the UI thread drains on that event (event_queue.hpp rule 3).
    auto       screen = ftxui::ScreenInteractive::Fullscreen();
    EventQueue queue{[&screen] { screen.PostEvent(ftxui::Event::Custom); }};
    auto       session = std::make_unique<Session>(std::move(*game), queue,
                                                   gomocupFactory(engineStackOptions(*config)));
    // A failed start leaves the session Closed; its lastError() is on the status line. The ABOUT
    // request goes out before the loop; a `go` typed before its reply is refused as busy.
    if (session->start()) (void)session->identify();

    tui::Shell shell(*session, screen.ExitLoopClosure());
    auto       view = ftxui::Renderer([&shell] {
        shell.drain();  // rule 5: drain on every frame too, then render once
        return shell.render();
    });
    auto       root = ftxui::CatchEvent(
        view, [&shell](const ftxui::Event& event) { return shell.onEvent(event); });
    // FTXUI v7.0.3 defaults to raising SIGINT on Ctrl-C even when it is handled (app.cpp
    // force_handle_ctrl_c_ = true), which would kill the app before the engine is closed below.
    // The shell handles Ctrl-C as quit instead.
    screen.ForceHandleCtrlC(false);
    screen.Loop(root);

    // Close the engine on the UI thread while the queue and the screen still exist.
    session.reset();
    return 0;
}
