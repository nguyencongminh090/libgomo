// Entry point of gomo-cli (TUI layer): parses the flags, builds the session over a Gomocup engine
// stack and runs the FTXUI loop (planning gomo-cli, "Thread model").
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>

#include "core/batch_runner.hpp"
#include "core/cli_args.hpp"
#include "core/event_queue.hpp"
#include "core/extension_file.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/version.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "gomo/profile/loader.hpp"
#include "tui/shell.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gomocup_protocol.hpp"

namespace {

// Reads the `--ext` files in order (planning F8) into one profile. A bad line or file is skipped
// and reported as `file:line: text`; the app starts without it.
gomo::cli::Extensions loadExtensions(const std::vector<std::string>& paths,
                                     gomo::cli::Protocol             protocol,
                                     std::vector<std::string>&       errors) {
    gomo::cli::Extensions extensions;
    for (const std::string& path : paths) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            errors.push_back(path + ": cannot read the extension file");
            continue;
        }
        const std::string text{std::istreambuf_iterator<char>{in}, {}};
        for (const auto& error : gomo::cli::loadExtensionFile(path, text, extensions)) {
            errors.push_back(error.message());
        }
    }
    if (protocol == gomo::cli::Protocol::Gomocup) {
        for (const auto& error : gomo::dropGomocupTerminalShapes(extensions.profile)) {
            errors.push_back(error.message());
        }
    }
    return extensions;
}

}  // namespace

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
    if (config->loadFile) {
        std::ifstream in(*config->loadFile, std::ios::binary);
        if (!in) {
            std::cerr << "gomo-cli: --load: cannot read " << *config->loadFile << '\n';
            return 2;
        }
        const std::string script{std::istreambuf_iterator<char>{in}, {}};
        if (auto loaded = game->load(script); !loaded) {
            std::cerr << "gomo-cli: --load: line " << loaded.error().line << ": "
                      << loaded.error().text << '\n';
            return 2;
        }
    }

    std::vector<std::string> extErrors;
    Extensions extensions = loadExtensions(config->extFiles, config->protocol, extErrors);
    for (const ExtEntry& entry : extensions.entries) {
        if (auto applied = game->apply(ExtSet{entry.target, entry.key, entry.value}); !applied) {
            extErrors.push_back(
                gomo::profile::LoadError{entry.source, applied.error().text}.message());
        }
    }
    EngineStackOptions options = engineStackOptions(*config);
    if (auto parser = gomocupExtensionParser(extensions.profile)) {
        options.extraParser = std::move(*parser);
    } else {
        extErrors.push_back(parser.error());
    }
    for (auto& error : setExtensionFrames(extensions.profile, options)) {
        extErrors.push_back(std::move(error));
    }
    if (options.protocol == Protocol::Gomocup) {
        options.capabilities = gomo::gomocupProfileCapabilities(extensions.profile);
        options.blocks       = gomo::gomocupProfileBlocks(extensions.profile);
        if (auto encoder = gomo::gomocupProfileRequestEncoder(extensions.profile)) {
            options.requestEncoder = std::move(*encoder);
        } else {
            extErrors.push_back(std::move(encoder.error()));
        }
        options.profileOptions = std::move(extensions.profile.options);
        if (auto fatal = gomo::gomocupProfileFatalErrors(extensions.profile)) {
            options.fatalError = std::move(*fatal);
        } else {
            extErrors.push_back(std::move(fatal.error()));
        }
    }

    if (config->batch || config->scriptFile) {
        std::string script;
        if (config->scriptFile) {
            std::ifstream in(*config->scriptFile, std::ios::binary);
            if (!in) {
                std::cerr << "gomo-cli: --script: cannot read " << *config->scriptFile << '\n';
                return 2;
            }
            script.assign(std::istreambuf_iterator<char>{in}, {});
        } else {
            script.assign(std::istreambuf_iterator<char>{std::cin}, {});
        }
        BatchSignal signal;
        EventQueue  queue{[&signal] { signal.notify(); }};
        auto        session =
            std::make_unique<Session>(std::move(*game), queue, engineFactory(std::move(options)));
        session->setExtensions(std::move(extensions.profile.commands));
        if (auto started = session->start(); !started) {
            std::cerr << "gomo-cli: " << started.error().text << '\n';
            return 1;
        }
        const BatchResult result = runBatch(
            *session, script, BatchOptions{.json = config->json},
            [](std::string_view line) { std::cout << line << '\n'; },
            [&signal] { signal.wait(std::chrono::milliseconds{50}); });
        session.reset();
        for (const auto& error : extErrors) std::cerr << "gomo-cli: " << error << '\n';
        return result.exitCode;
    }

    // Declaration order is the teardown contract: the session (and its engine threads) goes
    // before the queue whose wake it may still fire, and the queue before the screen that wake
    // posts to. The wake only posts; the UI thread drains on that event (event_queue.hpp rule 3).
    auto       screen = ftxui::ScreenInteractive::Fullscreen();
    EventQueue queue{[&screen] { screen.PostEvent(ftxui::Event::Custom); }};
    auto       session =
        std::make_unique<Session>(std::move(*game), queue, engineFactory(std::move(options)));
    session->setExtensions(std::move(extensions.profile.commands));
    // A failed start leaves the session Closed; its lastError() is on the status line. The ABOUT
    // request goes out before the loop; a `go` typed before its reply is refused as busy.
    if (session->start()) (void)session->identify();

    // The wake lets `engine restart` draw "restarting" before it blocks (Shell::render, CLI-16).
    tui::Shell shell(*session, screen.ExitLoopClosure(),
                     [&screen] { screen.PostEvent(ftxui::Event::Custom); });
    shell.setBoardTheme(config->ascii ? tui::BoardTheme::Ascii : tui::BoardTheme::Unicode);
    shell.setSplitFooter(true);
    if (!extErrors.empty()) {
        std::string shown = extErrors.front();
        if (extErrors.size() > 1)
            shown += std::format(" (+{} more, printed on exit)", extErrors.size() - 1);
        shell.showError(std::move(shown));
    }
    auto view = ftxui::Renderer([&shell, &screen] {
        shell.drain();  // rule 5: drain on every frame too, then render once
        return shell.render(screen.dimx());
    });
    auto root = ftxui::CatchEvent(
        view, [&shell](const ftxui::Event& event) { return shell.onEvent(event); });
    // FTXUI v7.0.3 defaults to raising SIGINT on Ctrl-C even when it is handled (app.cpp
    // force_handle_ctrl_c_ = true), which would kill the app before the engine is closed below.
    // The shell handles Ctrl-C as quit instead.
    screen.ForceHandleCtrlC(false);
    screen.Loop(root);

    // Close the engine on the UI thread while the queue and the screen still exist.
    session.reset();
    // The fullscreen loop hid stderr: the load errors are printed once it has ended.
    for (const auto& error : extErrors) std::cerr << "gomo-cli: " << error << '\n';
    return 0;
}
