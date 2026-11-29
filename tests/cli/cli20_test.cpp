// CLI-20: board aesthetics (Unicode theme, hoshi on 15x15 and 19x19, stone colors, --ascii flag)
// and analysis table readability (score coloring, auto-hiding empty visits/win/draw columns).
#include <doctest.h>

#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <string>
#include <string_view>
#include <vector>

#include "core/cli_args.hpp"
#include "core/game.hpp"
#include "core/view_models.hpp"
#include "tui/panels.hpp"

using gomo::Coord;
using gomo::cli::AnalysisRow;
using gomo::cli::AnalysisView;
using gomo::cli::BoardSize;
using gomo::cli::Game;
using gomo::cli::tui::BoardTheme;

namespace {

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

}  // namespace

TEST_CASE("cli20_ascii_flag: --ascii defaults to false and sets ascii mode") {
    const std::vector<std::string_view> defArgs = {"--engine", "e"};
    auto                                defCfg  = gomo::cli::parseArgs(defArgs);
    REQUIRE(defCfg);
    CHECK_FALSE(defCfg->ascii);

    const std::vector<std::string_view> asciiArgs = {"--engine", "e", "--ascii"};
    auto                                asciiCfg  = gomo::cli::parseArgs(asciiArgs);
    REQUIRE(asciiCfg);
    CHECK(asciiCfg->ascii);

    const std::vector<std::string_view> badArgs = {"--engine", "e", "--ascii=1"};
    CHECK_FALSE(gomo::cli::parseArgs(badArgs).has_value());
}

TEST_CASE("cli20_unicode_board: Unicode stones, colors, and hoshi on 15x15 and 19x19") {
    auto g15 = Game::create(BoardSize{15, 15});
    REQUIRE(g15);
    REQUIRE(g15->play(Coord{7, 7}));  // Black at tengen
    REQUIRE(g15->play(Coord{7, 6}));  // White (last move)

    const auto view15   = gomo::cli::makeBoardView(*g15);
    const auto screen15 = draw(gomo::cli::tui::renderBoard(view15, BoardTheme::Unicode), 60, 17);
    const auto rows15   = linesOf(screen15);

    // 15x15 has labelWidth=2 + space=3 -> cell (x,y) starts at col 3 + x*3, row y + 1.
    // Black stone at (7,7): col 3 + 21 = 24 -> " ● " with Cyan + bold.
    CHECK(screen15.CellAt(25, 8).character == "●");
    CHECK(screen15.CellAt(25, 8).foreground_color == ftxui::Color::Cyan);
    CHECK(screen15.CellAt(25, 8).bold);

    // White last move at (7,6): col 24..26 = "[○]" in Yellow.
    CHECK(screen15.CellAt(24, 7).character == "[");
    CHECK(screen15.CellAt(25, 7).character == "○");
    CHECK(screen15.CellAt(26, 7).character == "]");
    CHECK(screen15.CellAt(25, 7).foreground_color == ftxui::Color::Yellow);

    // Hoshi at (3,3): col 3 + 9 + 1 = 13, row 4 -> "+". Non-hoshi (2,3): "·".
    CHECK(screen15.CellAt(13, 4).character == "+");
    CHECK(screen15.CellAt(10, 4).character == "·");
    // Remaining 3 corner hoshi: (11,3), (3,11), (11,11).
    CHECK(screen15.CellAt(3 + 11 * 3 + 1, 4).character == "+");
    CHECK(screen15.CellAt(3 + 3 * 3 + 1, 12).character == "+");
    CHECK(screen15.CellAt(3 + 11 * 3 + 1, 12).character == "+");

    // Panel title uses Unicode stone glyph.
    const auto panel15 =
        linesOf(draw(gomo::cli::tui::renderBoardPanel(view15, true, BoardTheme::Unicode), 60, 19));
    CHECK(panel15[0].contains("black (●) to move"));

    // 19x19 has 9 hoshi at {3,9,15} x {3,9,15}.
    auto g19 = Game::create(BoardSize{19, 19});
    REQUIRE(g19);
    const auto screen19 = draw(
        gomo::cli::tui::renderBoard(gomo::cli::makeBoardView(*g19), BoardTheme::Unicode), 70, 21);
    for (int hx : {3, 9, 15}) {
        for (int hy : {3, 9, 15}) {
            CHECK(screen19.CellAt(3 + hx * 3 + 1, hy + 1).character == "+");
        }
    }
    CHECK(screen19.CellAt(3 + 0 * 3 + 1, 1).character == "·");
}

TEST_CASE("cli20_score_colors: positive, negative, and mate scores are color-coded") {
    AnalysisView view;
    view.depth = "12";
    view.score = "+45";
    view.rows.push_back(AnalysisRow{.rank     = "1",
                                    .move     = "h8",
                                    .score    = "+M3",
                                    .visits   = "-",
                                    .winrate  = "-",
                                    .drawrate = "-",
                                    .pv       = "h8"});
    view.rows.push_back(AnalysisRow{.rank     = "2",
                                    .move     = "i8",
                                    .score    = "-M5",
                                    .visits   = "-",
                                    .winrate  = "-",
                                    .drawrate = "-",
                                    .pv       = "i8"});
    view.rows.push_back(AnalysisRow{.rank     = "3",
                                    .move     = "g8",
                                    .score    = "-120",
                                    .visits   = "-",
                                    .winrate  = "-",
                                    .drawrate = "-",
                                    .pv       = "g8"});
    const auto screen = draw(gomo::cli::tui::renderAnalysis(view, false, false), 70, 8);
    const auto rows   = linesOf(screen);

    // Summary "+45" on row 0 is green.
    const auto sumPos = rows[0].find("+45");
    REQUIRE(sumPos != std::string::npos);
    CHECK(screen.CellAt(static_cast<int>(sumPos), 0).foreground_color == ftxui::Color::Green);

    // Row 1 "+M3" on row 3 is green + bold.
    const auto matePos = rows[3].find("+M3");
    REQUIRE(matePos != std::string::npos);
    CHECK(screen.CellAt(static_cast<int>(matePos), 3).foreground_color == ftxui::Color::Green);
    CHECK(screen.CellAt(static_cast<int>(matePos), 3).bold);

    // Row 2 "-M5" on row 4 is red + bold.
    const auto matedPos = rows[4].find("-M5");
    REQUIRE(matedPos != std::string::npos);
    CHECK(screen.CellAt(static_cast<int>(matedPos), 4).foreground_color == ftxui::Color::Red);
    CHECK(screen.CellAt(static_cast<int>(matedPos), 4).bold);

    // Row 3 "-120" on row 5 is red (not bold).
    const auto negPos = rows[5].find("-120");
    REQUIRE(negPos != std::string::npos);
    CHECK(screen.CellAt(static_cast<int>(negPos), 5).foreground_color == ftxui::Color::Red);
    CHECK_FALSE(screen.CellAt(static_cast<int>(negPos), 5).bold);
}

TEST_CASE("cli20_autohide_cols: empty visits, win, and draw columns are auto-hidden") {
    AnalysisView allEmpty;
    allEmpty.rows.push_back(AnalysisRow{.rank     = "1",
                                        .move     = "h8",
                                        .score    = "+20",
                                        .visits   = "-",
                                        .winrate  = "-",
                                        .drawrate = "-",
                                        .pv       = "h8 i8 j8"});
    const auto compact =
        linesOf(draw(gomo::cli::tui::renderAnalysis(allEmpty, false, true), 60, 6));
    CHECK(compact[2].contains("# move  score pv"));
    CHECK_FALSE(compact[2].contains("visits"));
    CHECK_FALSE(compact[2].contains("win"));
    CHECK_FALSE(compact[2].contains("draw"));
    CHECK(compact[3].contains("1 h8      +20 h8 i8 j8"));

    // When only visits is populated, visits stays and win/draw stay hidden.
    AnalysisView partial   = allEmpty;
    partial.rows[0].visits = "1.5K";
    const auto partialLines =
        linesOf(draw(gomo::cli::tui::renderAnalysis(partial, false, true), 60, 6));
    CHECK(partialLines[2].contains("visits"));
    CHECK_FALSE(partialLines[2].contains("win"));
    CHECK_FALSE(partialLines[2].contains("draw"));
    CHECK(partialLines[3].contains("1.5K"));
}
