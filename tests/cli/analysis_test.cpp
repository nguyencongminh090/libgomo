// CLI-08: the analysis panel (F2) and `analyze` (YXANALZ). Unit tests of the merged report and
// the view-model, panel snapshots, and the session against the scripted fake engine through the
// real stack, with this test thread playing the UI thread (wait on the wake, then drain).
#include <doctest.h>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/analysis.hpp"
#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/protocol.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "core/view_models.hpp"
#include "tui/panels.hpp"
#include "tui/shell.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace std::chrono_literals;
using ftxui::Event;
using gomo::BestMoveEvent;
using gomo::Candidate;
using gomo::Coord;
using gomo::InfoEvent;
using gomo::Limits;
using gomo::MessageEvent;
using gomo::Score;
using gomo::cli::AnalysisEnd;
using gomo::cli::AnalysisReport;
using gomo::cli::AnalysisView;
using gomo::cli::EngineStackOptions;
using gomo::cli::EventQueue;
using gomo::cli::Game;
using gomo::cli::LineDirection;
using gomo::cli::Panel;
using gomo::cli::QueueItem;
using gomo::cli::RawLine;
using gomo::cli::Session;
using gomo::cli::SessionState;

namespace {

using Lines = std::vector<std::string>;

Candidate ranked(int rank, std::vector<Coord> line, int score) {
    Candidate c;
    c.rank               = rank;
    c.move               = line.front();
    c.score              = Score{Score::Kind::Eval, score};
    c.principalVariation = std::move(line);
    return c;
}

InfoEvent rankLine(int depth, Candidate candidate) {
    InfoEvent info;
    info.depth = depth;
    if (candidate.rank == 1) {
        info.score              = candidate.score;
        info.principalVariation = candidate.principalVariation;
    }
    info.candidates.push_back(std::move(candidate));
    return info;
}

Lines text(const ftxui::Element& element, int width, int height) {
    auto screen =
        ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, element);
    Lines out;
    for (int y = 0; y < screen.dimy(); ++y) {
        std::string row;
        for (int x = 0; x < screen.dimx(); ++x) row += screen.PixelAt(x, y).character;
        row.erase(row.find_last_not_of(' ') + 1);
        out.push_back(std::move(row));
    }
    return out;
}

bool anyContains(const Lines& lines, std::string_view part) {
    return std::ranges::any_of(lines, [part](const std::string& l) { return l.contains(part); });
}

// The UI side of one session over the fake engine (same shape as the CLI-05 rig).
struct Rig {
    std::mutex               mutex;
    std::condition_variable  cv;
    std::uint64_t            wakes{0};
    EventQueue               queue{[this] {
        {
            std::scoped_lock lock(mutex);
            ++wakes;
        }
        cv.notify_all();
    }};
    std::vector<QueueItem>   log;
    std::unique_ptr<Session> session;

    explicit Rig(Lines args) {
        auto game = Game::create();
        REQUIRE(game);
        game->setLimits(Limits{.turnTime = 5000ms});
        EngineStackOptions options;
        options.process.program = GOMO_FAKE_GOMOCUP;
        options.process.args    = std::move(args);
        options.deadline.grace  = 300ms;
        session =
            std::make_unique<Session>(std::move(*game), queue, gomo::cli::gomocupFactory(options));
        REQUIRE(session->start());
    }
    ~Rig() { session.reset(); }  // closes the engine before the queue goes
    Rig(const Rig&)            = delete;
    Rig& operator=(const Rig&) = delete;

    void pump() {
        auto items = session->processEvents();
        log.insert(log.end(), items.begin(), items.end());
    }

    template <class Pred> bool waitFor(Pred done, std::chrono::milliseconds limit = 10s) {
        const auto deadline = std::chrono::steady_clock::now() + limit;
        for (;;) {
            std::uint64_t seen = 0;
            {
                std::scoped_lock lock(mutex);
                seen = wakes;
            }
            pump();
            if (done()) return true;
            std::unique_lock lock(mutex);
            if (!cv.wait_until(lock, deadline, [&] { return wakes != seen; })) {
                lock.unlock();
                pump();
                return done();
            }
        }
    }

    template <class S> bool waitState() {
        return waitFor([this] { return std::holds_alternative<S>(session->state()); });
    }

    template <class S> [[nodiscard]] bool in() const {
        return std::holds_alternative<S>(session->state());
    }

    std::expected<gomo::cli::Handled, gomo::cli::SessionError> act(std::string_view line) {
        auto action = gomo::cli::parseCommand(line);
        REQUIRE(action);
        return session->handle(*action);
    }

    [[nodiscard]] Lines lines(LineDirection direction) const {
        Lines out;
        for (const auto& item : log) {
            if (const auto* raw = std::get_if<RawLine>(&item); raw && raw->direction == direction) {
                out.push_back(raw->text);
            }
        }
        return out;
    }

    // The lines sent between YXANALZ and its DONE.
    [[nodiscard]] Lines analyzeList() const {
        const Lines sent = lines(LineDirection::Sent);
        auto        at   = std::ranges::find(sent, "YXANALZ");
        Lines       out;
        if (at == sent.end()) return out;
        for (++at; at != sent.end() && *at != "DONE"; ++at) out.push_back(*at);
        return out;
    }
};

}  // namespace

TEST_CASE("cli08_parse: analyze takes one or more cells; bare analyze is an error") {
    using gomo::cli::Analyze;
    using gomo::cli::CoordSpec;
    auto parsed = gomo::cli::parseCommand("analyze h8 i9 7,7");
    REQUIRE(parsed);
    const auto* analyze = std::get_if<Analyze>(&*parsed);
    REQUIRE(analyze);
    CHECK(analyze->cells == std::vector<CoordSpec>{{CoordSpec::Form::Letter, 7, 8},
                                                   {CoordSpec::Form::Letter, 8, 9},
                                                   {CoordSpec::Form::Xy, 7, 7}});
    auto bare = gomo::cli::parseCommand("analyze");
    REQUIRE_FALSE(bare);
    CHECK(bare.error().column == 8);
    CHECK(bare.error().text.contains("missing coordinate"));
    auto bad = gomo::cli::parseCommand("analyze h8 zz");
    REQUIRE_FALSE(bad);
    CHECK(bad.error().column == 12);
}

TEST_CASE("cli08_parse: a script line with analyze is refused as engine work, also bare") {
    auto game = Game::create();
    REQUIRE(game);
    for (std::string_view line : {"analyze", "analyze h8", "go time=abc"}) {
        CAPTURE(line);
        auto loaded = game->load("play h8\n" + std::string(line) + "\n");
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().line == 2);
        CHECK(loaded.error().text.ends_with("is not allowed in a game script"));
    }
}

TEST_CASE("cli08_report: per-PV lines build the table; summary fields keep their last value") {
    AnalysisReport report;
    CHECK(report.empty());
    report.add(rankLine(2, ranked(1, {{7, 7}, {8, 8}}, 30)));
    report.add(rankLine(2, ranked(2, {{6, 6}}, 20)));
    InfoEvent summary;  // Rapfi's closing line: nodes and time, no PV, no candidates
    summary.depth   = 3;
    summary.nodes   = 2000;
    summary.elapsed = 5ms;
    summary.score   = Score{Score::Kind::Eval, 25};
    report.add(summary);
    report.add(rankLine(3, ranked(2, {{8, 6}, {7, 7}}, 22)));  // replaces rank 2

    CHECK_FALSE(report.empty());
    CHECK(report.depth() == 3);
    CHECK(report.nodes() == 2000);
    CHECK(report.elapsed() == 5ms);
    CHECK(report.nps() == 400'000);
    CHECK(report.score() == Score{Score::Kind::Eval, 25});
    CHECK(report.bestLine() == std::vector<Coord>{{7, 7}, {8, 8}});  // the summary had none
    REQUIRE(report.candidates().size() == 2);
    CHECK(report.candidates()[0].rank == 1);
    CHECK(report.candidates()[1].principalVariation == std::vector<Coord>{{8, 6}, {7, 7}});

    report.clear();
    CHECK(report.empty());
    CHECK(report.candidates().empty());
    CHECK_FALSE(report.depth());
}

TEST_CASE("cli08_report: rows sort by rank, unranked rows merge by move after them") {
    AnalysisReport report;
    report.add(rankLine(1, ranked(3, {{1, 1}}, 5)));
    Candidate loose;
    loose.move    = Coord{4, 4};
    loose.visits  = 10;
    InfoEvent one = {};
    one.candidates.push_back(loose);
    report.add(one);
    report.add(rankLine(1, ranked(1, {{2, 2}}, 9)));
    loose.visits = 20;
    InfoEvent two;
    two.candidates.push_back(loose);
    report.add(two);
    REQUIRE(report.candidates().size() == 3);
    CHECK(report.candidates()[0].rank == 1);
    CHECK(report.candidates()[1].rank == 3);
    CHECK_FALSE(report.candidates()[2].rank);
    CHECK(report.candidates()[2].visits == 20);
}

TEST_CASE("cli08_nps: nodes per second needs nodes and time from one line, never divides by 0") {
    CHECK(gomo::cli::nodesPerSecond(1000, 0ms) == std::nullopt);
    CHECK(gomo::cli::nodesPerSecond(1000, std::nullopt) == std::nullopt);
    CHECK(gomo::cli::nodesPerSecond(std::nullopt, 10ms) == std::nullopt);
    CHECK(gomo::cli::nodesPerSecond(1'819'000, 1470ms) == 1'237'414);
    AnalysisReport report;
    InfoEvent      first;
    first.nodes   = 300;
    first.elapsed = 0ms;  // Rapfi's `Time 0ms` lines
    report.add(first);
    CHECK_FALSE(report.nps());
    InfoEvent later;  // time without nodes: no speed from mixed lines
    later.elapsed = 10ms;
    report.add(later);
    CHECK_FALSE(report.nps());
    CHECK(report.nodes() == 300);
}

TEST_CASE("cli08_score: Eval, MateIn and MatedIn scores and counts are formatted") {
    CHECK(gomo::cli::formatScore(Score{Score::Kind::Eval, 34}) == "+34");
    CHECK(gomo::cli::formatScore(Score{Score::Kind::Eval, -12}) == "-12");
    CHECK(gomo::cli::formatScore(Score{Score::Kind::Eval, 0}) == "0");
    CHECK(gomo::cli::formatScore(Score{Score::Kind::MateIn, 5}) == "+M5");
    CHECK(gomo::cli::formatScore(Score{Score::Kind::MatedIn, 3}) == "-M3");
    CHECK(gomo::cli::formatCount(950) == "950");
    CHECK(gomo::cli::formatCount(9999) == "9999");
    CHECK(gomo::cli::formatCount(12'345) == "12.3K");
    CHECK(gomo::cli::formatCount(400'000) == "400K");
    CHECK(gomo::cli::formatCount(4'560'000) == "4.56M");
    CHECK(gomo::cli::formatCount(1'200'000'000) == "1.20G");
}

TEST_CASE("wkr05_cli_score: MateUnknown and MatedUnknown format as +M* and -M*") {
    CHECK(gomo::cli::formatScore(Score{Score::Kind::MateUnknown, 0}) == "+M*");
    CHECK(gomo::cli::formatScore(Score{Score::Kind::MatedUnknown, 0}) == "-M*");
    CHECK(gomo::cli::formatScore(Score{Score::Kind::MateUnknown, 7}) == "+M*");
    CHECK(gomo::cli::formatScore(Score{Score::Kind::MatedUnknown, 7}) == "-M*");
}

TEST_CASE("cli08_select: the table selection steps, clamps and starts at either end") {
    using gomo::cli::stepRow;
    CHECK(stepRow(std::nullopt, 1, 0) == std::nullopt);
    CHECK(stepRow(std::nullopt, 0, 3) == std::nullopt);
    CHECK(stepRow(std::nullopt, 1, 3) == 0u);
    CHECK(stepRow(std::nullopt, -1, 3) == 2u);
    CHECK(stepRow(0u, -1, 3) == 0u);
    CHECK(stepRow(1u, 5, 3) == 2u);
    CHECK(stepRow(7u, 0, 3) == 2u);  // the table shrank
    CHECK(stepRow(2u, 1, 0) == std::nullopt);
}

TEST_CASE("cli08_yxanalz: the predicate ends on no valid move and on V3's unknown command only") {
    const gomo::cli::GomocupProtocol protocol;
    CHECK(protocol.analysisEnd(MessageEvent{"ERROR No valid analyze move"}) ==
          AnalysisEnd::NoValidMove);
    CHECK(protocol.analysisEnd(MessageEvent{"ERROR Unknown command: YXANALZ"}) ==
          AnalysisEnd::Unsupported);
    for (std::string_view line :
         {"ERROR Coord is not valid or empty.", "ERROR Analyze move can not be a pass, ignored.",
          "ERROR Analyze move is a forbidden point, ignored.", "ERROR Unknown command: 7,7",
          "No valid analyze move"}) {
        CAPTURE(line);
        CHECK(protocol.analysisEnd(MessageEvent{std::string{line}}) == AnalysisEnd::None);
    }
    auto position = gomo::Position::create(15, 15);
    REQUIRE(position);
    const std::vector<Coord>  cells{{7, 7}};
    const gomo::SearchRequest request{gomo::Rules{}, *position, Limits{}};
    auto                      command = protocol.analyze(request, cells);
    REQUIRE(command);
    const auto& done = std::get<gomo::Command::Until>(command->completion).done;
    CHECK(done(MessageEvent{"ERROR Unknown command: YXANALZ"}));
    CHECK(done(BestMoveEvent{{7, 7}}));
    CHECK_FALSE(done(MessageEvent{"ERROR Coord is not valid or empty."}));
    CHECK_FALSE(done(MessageEvent{"ERROR Unknown command: 7,7"}));
}

TEST_CASE("cli08_analyze: analyze sends exactly its cells and fills the multi-PV table") {
    Rig r({"--analyze-check"});
    REQUIRE(r.act("analyze h8 i9"));
    CHECK(r.in<SessionState::Analyzing>());
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.analyzeList() == Lines{"7,7", "8,6"});
    const auto& report = r.session->analysis();
    REQUIRE(report.candidates().size() == 2);
    CHECK(report.candidates()[0].move == Coord{7, 7});
    CHECK(report.candidates()[1].move == Coord{8, 6});
    CHECK(report.candidates()[1].score == Score{Score::Kind::Eval, 30});
    CHECK(report.depth() == 3);
    CHECK(report.nodes() == 2000);
    CHECK(report.nps() == 400'000);
    CHECK(r.session->analysisEnd() == AnalysisEnd::None);

    const AnalysisView view = gomo::cli::makeAnalysisView(*r.session, 1);
    CHECK(view.depth == "3");
    CHECK(view.nodes == "2000");
    CHECK(view.nps == "400K");
    CHECK(view.time == "0.01s");
    REQUIRE(view.rows.size() == 2);
    CHECK(view.rows[0].rank == "1");
    CHECK(view.rows[0].move == "h8");
    CHECK(view.rows[0].score == "+40");
    CHECK(view.rows[1].move == "i9");
    CHECK(view.rows[1].visits == "-");
    CHECK(view.selected == 1u);
    CHECK(view.preview == report.candidates()[1].principalVariation);
    CHECK(view.status.empty());
}

TEST_CASE("cli08_offboard: a cell off the board refuses analyze and sends nothing") {
    Rig  r({"--analyze-check"});
    auto refused = r.act("analyze h8 p16");
    REQUIRE_FALSE(refused);
    CHECK(refused.error().text == "p16 is off the board");
    CHECK(r.in<SessionState::Idle>());
    REQUIRE(r.act("cmd ABOUT --until about"));  // a marker: anything sent before it is logged
    REQUIRE(r.waitState<SessionState::Idle>());
    const Lines sent = r.lines(LineDirection::Sent);
    CHECK(std::ranges::find(sent, "YXANALZ") == sent.end());
}

TEST_CASE("cli08_entries: a rejected cell shows its ERROR and the analysis still answers") {
    Rig r({"--analyze-check"});
    REQUIRE(r.act("play h8"));
    REQUIRE(r.act("analyze h8 i9"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.analyzeList() == Lines{"7,7", "8,6"});  // the occupied cell goes to the engine
    const Lines received = r.lines(LineDirection::Received);
    const auto  error    = std::ranges::find(received, "ERROR Coord is not valid or empty.");
    const auto  move     = std::ranges::find(received, "8,6");
    CHECK(error < move);
    CHECK(move != received.end());
    REQUIRE(r.session->analysis().candidates().size() == 1);
    CHECK(r.session->analysis().candidates()[0].move == Coord{8, 6});
    CHECK(r.session->analysisEnd() == AnalysisEnd::None);
    CHECK(r.session->lastError() == "ERROR Coord is not valid or empty.");
}

TEST_CASE("cli08_novalid: no valid cell ends the analysis with its reason") {
    Rig r({"--analyze-check"});
    REQUIRE(r.act("play h8"));
    REQUIRE(r.act("analyze h8"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->analysisEnd() == AnalysisEnd::NoValidMove);
    CHECK(r.session->lastError() == "ERROR No valid analyze move");
    CHECK(gomo::cli::makeAnalysisView(*r.session, std::nullopt).status == "no valid analyze move");
    REQUIRE(r.act("go"));  // usable again; a new request clears the reason
    CHECK(r.session->analysisEnd() == AnalysisEnd::None);
    REQUIRE(r.waitState<SessionState::Idle>());
}

TEST_CASE("cli08_unsupported: V3's unknown-command reply ends it as unsupported, not a hang") {
    Rig r({"--v3"});
    REQUIRE(r.act("analyze h8 i9"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->analysisEnd() == AnalysisEnd::Unsupported);
    CHECK(r.session->lastError() == "analysis unsupported by the engine");
    CHECK(gomo::cli::makeAnalysisView(*r.session, std::nullopt).status == "analysis unsupported");
    // The list lines and DONE come back as unknown commands after the request ended: they stay
    // in the console and change nothing.
    REQUIRE(r.waitFor([&] {
        const Lines received = r.lines(LineDirection::Received);
        return std::ranges::find(received, "ERROR Unknown command: DONE") != received.end();
    }));
    CHECK(r.in<SessionState::Idle>());
    REQUIRE(r.act("go"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->bestMove().has_value());
}

TEST_CASE("cli08_stop: stop ends a thinking analysis; its table stays") {
    Rig r({"--analyze-check", "--think"});
    REQUIRE(r.act("analyze h8 i9"));
    REQUIRE(r.waitFor([&] { return r.session->analysis().nodes().has_value(); }));
    CHECK(r.in<SessionState::Analyzing>());
    REQUIRE(r.act("stop"));
    CHECK(r.in<SessionState::Stopping>());
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK(r.session->analysis().candidates().size() == 2);
    const Lines sent = r.lines(LineDirection::Sent);
    CHECK(std::ranges::find(sent, "YXSTOP") != sent.end());
}

TEST_CASE("cli08_force: analyze over a search stops it, then analyzes the given cells") {
    Rig r({"--analyze-check", "--think"});
    REQUIRE(r.act("go time=0"));
    REQUIRE(r.act("analyze h8 i9"));
    CHECK(r.in<SessionState::Stopping>());
    REQUIRE(r.waitState<SessionState::Analyzing>());
    REQUIRE(r.waitFor([&] { return r.session->analysis().candidates().size() == 2; }));
    CHECK(r.analyzeList() == Lines{"7,7", "8,6"});
    REQUIRE(r.act("stop"));
    REQUIRE(r.waitState<SessionState::Idle>());
}

TEST_CASE("cli08_preview: the preview is dropped once the position changes") {
    Rig r({"--analyze-check"});
    REQUIRE(r.act("analyze h8 i9"));
    REQUIRE(r.waitState<SessionState::Idle>());
    CHECK_FALSE(gomo::cli::makeAnalysisView(*r.session, 0).preview.empty());
    REQUIRE(r.act("play a1"));
    const AnalysisView view = gomo::cli::makeAnalysisView(*r.session, 0);
    CHECK(view.preview.empty());
    CHECK(view.rows.size() == 2);
    CHECK(view.status == "report of another position");
    REQUIRE(r.act("undo"));
    CHECK_FALSE(gomo::cli::makeAnalysisView(*r.session, 0).preview.empty());
}

TEST_CASE("cli08_panel: the panel shows the summary, the status and the table") {
    AnalysisView view;
    view.depth    = "19";
    view.nodes    = "3.64M";
    view.nps      = "1.22M";
    view.time     = "2.97s";
    view.score    = "-144";
    view.bestLine = "h9 i9 g7";
    view.status   = "no valid analyze move";
    view.rows.push_back({.rank     = "1",
                         .move     = "i9",
                         .score    = "+30",
                         .visits   = "1.2K",
                         .winrate  = "52.3%",
                         .drawrate = "-",
                         .pv       = "i9 g9",
                         .line     = {}});
    view.rows.push_back({.rank     = "2",
                         .move     = "h8",
                         .score    = "+M5",
                         .visits   = "-",
                         .winrate  = "-",
                         .drawrate = "-",
                         .pv       = "h8",
                         .line     = {}});
    view.selected      = 1;
    const Lines screen = text(gomo::cli::tui::renderAnalysisPanel(view, true), 80, 10);
    CHECK(screen[0].contains("Analysis"));
    CHECK(screen[1].contains("depth 19  nodes 3.64M  nps 1.22M  time 2.97s  score -144"));
    CHECK(screen[2].contains("best  h9 i9 g7"));
    CHECK(screen[3].contains("no valid analyze move"));
    CHECK(screen[4].contains("  # move  score visits    win   draw pv"));
    CHECK(screen[5].contains("  1 i9      +30   1.2K  52.3%      - i9 g9"));
    CHECK(screen[6].contains("> 2 h8      +M5      -      -      - h8"));
}

TEST_CASE("cli08_keys: a focuses the analysis panel, Down selects a row, the board previews it") {
    Rig r({"--analyze-check"});
    REQUIRE(r.act("analyze h8 i9"));
    REQUIRE(r.waitState<SessionState::Idle>());
    gomo::cli::tui::Shell shell(*r.session, [] {});
    CHECK(shell.onEvent(Event::Character('a')));
    CHECK(shell.focus() == Panel::Analysis);
    CHECK_FALSE(shell.analysisRow());
    CHECK(shell.onEvent(Event::ArrowDown));
    CHECK(shell.analysisRow() == 0u);
    CHECK(shell.onEvent(Event::ArrowDown));
    CHECK(shell.onEvent(Event::ArrowDown));
    CHECK(shell.analysisRow() == 1u);  // clamped at the last row
    // Row 2's line is i9 then the fake's reply cell h8: PV numbers 1 on i9 and 2 on h8.
    Lines screen = text(shell.render(), 170, 40);
    CHECK(anyContains(screen, "> 2 i9      +30"));
    CHECK(anyContains(screen, " 9  .  .  .  .  .  .  .  .  1  ."));
    CHECK(anyContains(screen, " 8  .  .  .  .  .  .  .  2  ."));
    CHECK(shell.onEvent(Event::Tab));  // Tab leaves for the first panel of the shell's order
    CHECK(shell.focus() == Panel::Board);
    // Without the focus the board draws the best line again (h8 alone).
    screen = text(shell.render(), 170, 40);
    CHECK(anyContains(screen, " 8  .  .  .  .  .  .  .  1  ."));
    CHECK_FALSE(anyContains(screen, " 9  .  .  .  .  .  .  .  .  1  ."));
}

TEST_CASE("cli08_panel: a selected row wider than the panel does not scroll it sideways") {
    AnalysisView view;
    view.depth = "21";
    view.rows.push_back({.rank     = "1",
                         .move     = "j8",
                         .score    = "-177",
                         .visits   = "-",
                         .winrate  = "-",
                         .drawrate = "-",
                         .pv       = std::string(200, 'x'),
                         .line     = {}});
    view.selected      = 0;
    const Lines screen = text(gomo::cli::tui::renderAnalysisPanel(view, false), 40, 8);
    CHECK(screen[1].starts_with("│depth 21  nodes"));
    CHECK(screen[4].starts_with("│> 1 j8     -177"));
}
