// CLI-21: responsive narrow-terminal layout, collapsible MoveList/Console panels with focus
// handoff, color-coded status badges + dedicated footer, and Analysis in the Tab cycle.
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
#include "core/view_models.hpp"
#include "tui/panels.hpp"
#include "tui/shell.hpp"

using ftxui::Event;
using gomo::cli::BoardSize;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::Panel;
using gomo::cli::Session;
using gomo::cli::StatusView;
using gomo::cli::tui::Shell;

namespace {

Game makeGame(BoardSize size = BoardSize{9, 9}) {
    auto created = Game::create(size);
    REQUIRE(created);
    return std::move(*created);
}

ftxui::Screen draw(ftxui::Element element, int width, int height) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, element);
    return screen;
}

std::vector<std::string> linesOf(const ftxui::Screen& screen) {
    std::vector<std::string> out;
    out.reserve(static_cast<std::size_t>(screen.dimy()));
    for (int y = 0; y < screen.dimy(); ++y) {
        std::string row;
        for (int x = 0; x < screen.dimx(); ++x) row += screen.CellAt(x, y).character;
        out.push_back(std::move(row));
    }
    return out;
}

bool anyLineContains(const std::vector<std::string>& lines, std::string_view needle) {
    for (const auto& line : lines) {
        if (line.contains(needle)) return true;
    }
    return false;
}

}  // namespace

TEST_CASE("cli21_tab_cycle: Tab cycles Board -> MoveList -> Console -> Analysis -> Board") {
    EventQueue queue;
    Session    session(makeGame(), queue, {});
    Shell      shell(session, [] {});

    CHECK(shell.focus() == Panel::Board);
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::MoveList);
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Console);
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Analysis);
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Board);

    CHECK(shell.onEvent(Event::TabReverse));
    CHECK(shell.focus() == Panel::Analysis);
    CHECK(shell.onEvent(Event::TabReverse));
    CHECK(shell.focus() == Panel::Console);
}

TEST_CASE("cli21_toggles: m and c toggle MoveList and Console with focus handoff") {
    EventQueue queue;
    Session    session(makeGame(), queue, {});
    Shell      shell(session, [] {});

    // Focus MoveList, then press 'm' to hide it -> focus moves to next visible panel (Console).
    CHECK(shell.onEvent(Event::Tab));
    REQUIRE(shell.focus() == Panel::MoveList);
    CHECK(shell.onEvent(Event::Character('m')));
    CHECK_FALSE(shell.showMoveList());
    CHECK(shell.focus() == Panel::Console);

    // Hide Console while focused -> focus moves to Analysis.
    CHECK(shell.onEvent(Event::Character('c')));
    CHECK_FALSE(shell.showConsole());
    CHECK(shell.focus() == Panel::Analysis);

    // Tab now cycles only Board <-> Analysis.
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Board);
    CHECK(shell.onEvent(Event::Tab));
    CHECK(shell.focus() == Panel::Analysis);

    // Rendered screen omits hidden panels.
    const auto hidden = linesOf(draw(shell.render(120), 120, 20));
    CHECK_FALSE(anyLineContains(hidden, "Moves"));
    CHECK_FALSE(anyLineContains(hidden, "Console"));
    CHECK(anyLineContains(hidden, "Analysis"));

    // Toggling them back restores both panels.
    CHECK(shell.onEvent(Event::Character('m')));
    CHECK(shell.onEvent(Event::Character('c')));
    CHECK(shell.showMoveList());
    CHECK(shell.showConsole());
    const auto restored = linesOf(draw(shell.render(120), 120, 20));
    CHECK(anyLineContains(restored, "Moves"));
    CHECK(anyLineContains(restored, "Console"));
}

TEST_CASE("cli21_responsive: narrow terminal stacks MoveList and Side below Board") {
    EventQueue queue;
    Session    session(makeGame(BoardSize{5, 5}), queue, {});
    Shell      shell(session, [] {});

    // Wide terminal (120 cols): Board and Moves share the top row.
    const auto wide = linesOf(draw(shell.render(120), 120, 20));
    REQUIRE_FALSE(wide.empty());
    CHECK(wide[0].contains("Board 5x5"));
    CHECK(wide[0].contains("Moves"));

    // Narrow terminal (70 cols): Board is on top, Moves appears on a lower row.
    const auto narrow = linesOf(draw(shell.render(70), 70, 26));
    REQUIRE(narrow.size() >= 10);
    CHECK(narrow[0].contains("Board 5x5"));
    CHECK_FALSE(narrow[0].contains("Moves"));
    CHECK(anyLineContains(narrow, "Moves"));
}

TEST_CASE("cli21_status_footer: state badges are color-coded and footer splits key hints") {
    const auto checkBadge = [](std::string state, bool down, ftxui::Color expected, bool isBold) {
        StatusView bar{.engine = "engine",
                       .state  = std::move(state),
                       .down   = down,
                       .rules  = "15x15 freestyle",
                       .side   = "black to move",
                       .hints  = "q quit"};
        const auto screen = draw(gomo::cli::tui::renderStatusBar(bar, false), 80, 1);
        // "engine: " is 8 columns, so state starts at x=8.
        CHECK(screen.CellAt(8, 0).foreground_color == expected);
        CHECK(screen.CellAt(8, 0).bold == isBold);
        // Hints are omitted when includeHints=false.
        CHECK_FALSE(linesOf(screen)[0].contains("q quit"));
    };
    checkBadge("idle", false, ftxui::Color::Green, false);
    checkBadge("searching", false, ftxui::Color::Cyan, true);
    checkBadge("analyzing", false, ftxui::Color::Cyan, true);
    checkBadge("restarting", false, ftxui::Color::Yellow, false);
    checkBadge("closed", true, ftxui::Color::Red, true);

    // With splitFooter enabled on Shell, status bar is second-to-last row and hints are last row.
    EventQueue queue;
    Session    session(makeGame(BoardSize{5, 5}), queue, {});
    Shell      shell(session, [] {});
    shell.setSplitFooter(true);
    const auto lines = linesOf(draw(shell.render(120), 120, 20));
    REQUIRE(lines.size() >= 2);
    const std::string& statusRow = lines[lines.size() - 2];
    const std::string& footerRow = lines[lines.size() - 1];
    CHECK(statusRow.contains("engine: closed"));
    CHECK_FALSE(statusRow.contains(": command"));
    CHECK(footerRow.contains(": command"));
    CHECK(footerRow.contains("m/c panels"));
}
