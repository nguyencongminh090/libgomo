// CLI-22: CommandLine UTF-8 cursor editing (Left/Right/Home/End/Delete/Backspace/Ctrl-W/Ctrl-U),
// cursor rendering at position, and multi-word Tab completion for subcommands and flags.
#include <doctest.h>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <string>
#include <vector>

#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "tui/panels.hpp"
#include "tui/shell.hpp"

using ftxui::Event;
using gomo::cli::CommandLine;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::Session;
using gomo::cli::tui::Shell;

namespace {

ftxui::Screen draw(ftxui::Element element, int width, int height) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, element);
    return screen;
}

}  // namespace

TEST_CASE("cli22_cursor_utf8: cursor movement and deletion respect UTF-8 code-point boundaries") {
    CommandLine line;
    line.insert("a棋b");  // 'a' (1B) + '棋' (3B) + 'b' (1B) = 5 bytes
    CHECK(line.cursor() == 5);

    CHECK(line.moveLeft());
    CHECK(line.cursor() == 4);  // before 'b'
    CHECK(line.moveLeft());
    CHECK(line.cursor() == 1);  // before '棋' (jumped 3 bytes)
    line.insert("é");           // 2 bytes inserted at offset 1 -> "aé棋b"
    CHECK(line.text() == "aé棋b");
    CHECK(line.cursor() == 3);  // after 'é', before '棋'

    // Delete removes '棋' (3 bytes) forward.
    CHECK(line.eraseForward());
    CHECK(line.text() == "aéb");
    CHECK(line.cursor() == 3);

    // Backspace removes 'é' (2 bytes) backward.
    CHECK(line.erase());
    CHECK(line.text() == "ab");
    CHECK(line.cursor() == 1);

    // Home / End.
    CHECK(line.moveHome());
    CHECK(line.cursor() == 0);
    CHECK_FALSE(line.moveLeft());
    CHECK_FALSE(line.erase());
    CHECK(line.moveEnd());
    CHECK(line.cursor() == 2);
    CHECK_FALSE(line.moveRight());
    CHECK_FALSE(line.eraseForward());

    // Ctrl-W deletes previous word, Ctrl-U clears the line.
    line.clear();
    line.insert("rule renju opening  ");
    CHECK(line.eraseWord());
    CHECK(line.text() == "rule renju ");
    CHECK(line.eraseWord());
    CHECK(line.text() == "rule ");
    CHECK(line.clearLine());
    CHECK(line.text().empty());
    CHECK(line.cursor() == 0);
    CHECK_FALSE(line.clearLine());
}

TEST_CASE("cli22_render_cursor: inverted cursor renders at cursor position and Shell routes keys") {
    // Cursor at index 2 of "play" -> ':' is col 0, 'p' col 1, 'l' col 2, 'a' col 3 (inverted!).
    const auto mid = draw(gomo::cli::tui::renderCommandLine("play", std::nullopt, {}, 2), 20, 1);
    CHECK(mid.CellAt(3, 0).inverted);
    CHECK_FALSE(mid.CellAt(2, 0).inverted);
    CHECK_FALSE(mid.CellAt(4, 0).inverted);

    // Shell command-line key routing for ArrowLeft, Home, Delete, CtrlW, CtrlU.
    auto created = Game::create();
    REQUIRE(created);
    EventQueue queue;
    Session    session(std::move(*created), queue, {});
    Shell      shell(session, [] {});

    CHECK(shell.onEvent(Event::Character(':')));
    for (char c : std::string("rule renju")) shell.onEvent(Event::Character(c));
    CHECK(shell.commandLine().cursor() == 10);
    CHECK(shell.onEvent(Event::Home));
    CHECK(shell.commandLine().cursor() == 0);
    // Backspace at index 0 of non-empty line stays in command mode.
    CHECK(shell.onEvent(Event::Backspace));
    CHECK(shell.commandActive());
    CHECK(shell.onEvent(Event::Delete));
    CHECK(shell.commandLine().text() == "ule renju");
    CHECK(shell.onEvent(Event::End));
    CHECK(shell.onEvent(Event::CtrlW));
    CHECK(shell.commandLine().text() == "ule ");
    CHECK(shell.onEvent(Event::CtrlU));
    CHECK(shell.commandLine().text().empty());
    // Backspace on empty line leaves command mode.
    CHECK(shell.onEvent(Event::Backspace));
    CHECK_FALSE(shell.commandActive());
}

TEST_CASE("cli22_complete_multi: multi-word Tab completion completes subcommands and flags") {
    CommandLine line;
    line.insert("rule r");
    CHECK(line.complete() == std::vector<std::string>{"renju"});
    CHECK(line.text() == "rule renju ");

    line.insert("op");
    CHECK(line.complete() == std::vector<std::string>{"opening"});
    CHECK(line.text() == "rule renju opening ");

    line.insert("sw");
    const auto swaps = line.complete();
    CHECK(swaps == std::vector<std::string>{"swap1", "swap2"});
    CHECK(line.text() == "rule renju opening swap");
    CHECK(line.candidates() == swaps);

    line.clear();
    line.insert("layout t");
    CHECK(line.complete() == std::vector<std::string>{"torus"});
    CHECK(line.text() == "layout torus ");
    CHECK(line.complete() == std::vector<std::string>{"off", "on"});

    line.clear();
    line.insert("engine ");
    CHECK(line.complete() == std::vector<std::string>{"restart"});
    CHECK(line.text() == "engine restart ");

    line.clear();
    line.insert("ext ");
    CHECK(line.complete() == std::vector<std::string>{"layout", "rule"});

    line.clear();
    line.insert("cmd ABOUT --f");
    CHECK(line.complete() == std::vector<std::string>{"--force"});
    CHECK(line.text() == "cmd ABOUT --force ");

    // Extension command flags completion.
    line.clear();
    const std::vector<std::string> ext{"vcn"};
    line.insert("vcn --u");
    CHECK(line.complete(ext) == std::vector<std::string>{"--until"});
    CHECK(line.text() == "vcn --until ");
}
