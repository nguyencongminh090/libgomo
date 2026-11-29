// CLI-14: parse-rule CustomEvents in the analysis panel's custom area (planning F8). The session
// against the fake engine replaying custom lines during a search (the test thread plays the UI
// thread, as in extension_session_test.cpp), the view-model, and panel snapshots.
#include <doctest.h>

#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/view_models.hpp"
#include "legacy/extension_file.hpp"
#include "legacy/gomocup_protocol.hpp"
#include "legacy/to_profile.hpp"
#include "tui/panels.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace std::chrono_literals;
using gomo::CustomEvent;
using gomo::Limits;
using namespace gomo::cli;
using namespace gomo::cli::legacy_ext;

namespace {

using Lines = std::vector<std::string>;

constexpr std::string_view kExt = R"(# CLI-14 rules
parse realtime regex="^MESSAGE REALTIME (\w+) (\d+,\d+)$" fields=kind:string,at:coord
parse note regex="^MESSAGE NOTE (.*)$" fields=text:string
parse c3 regex="^MESSAGE C3 (\d+)$" fields=n:int
parse c4 regex="^MESSAGE C4 (\d+)$" fields=n:int
parse c5 regex="^MESSAGE C5 (\d+)$" fields=n:int
)";

// Writes a replay file for the fake engine: its lines are printed after the first `OK`.
std::string replayFile(std::string_view name, std::string_view body) {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("gomo_cli14_" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir);
    const auto    path = dir / name;
    std::ofstream out(path);
    out << "OK\n" << body;
    return path.string();
}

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
    std::unique_ptr<Session> session;

    explicit Rig(const std::string& replay) {
        Extensions ext;
        REQUIRE(parseExtensionFile("t.ext", kExt, ext).empty());
        REQUIRE(checkGomocupParseRules(ext.parseRules).empty());
        EngineStackOptions options;
        options.process.program = GOMO_FAKE_GOMOCUP;
        options.process.args    = {"--replay", replay};
        options.deadline.grace  = 300ms;
        options.extraParser     = extensionLineParser(ext.parseRules);
        auto game               = Game::create();
        REQUIRE(game);
        game->setLimits(Limits{.turnTime = 5000ms});
        session =
            std::make_unique<Session>(std::move(*game), queue, gomocupFactory(std::move(options)));
        session->setExtensions(toProfile(ext).commands);
        REQUIRE(session->start());
    }
    ~Rig() { session.reset(); }
    Rig(const Rig&)            = delete;
    Rig& operator=(const Rig&) = delete;

    template <class Pred> bool waitFor(Pred done, std::chrono::milliseconds limit = 10s) {
        const auto deadline = std::chrono::steady_clock::now() + limit;
        for (;;) {
            std::uint64_t seen = 0;
            {
                std::scoped_lock lock(mutex);
                seen = wakes;
            }
            (void)session->processEvents();
            if (done()) return true;
            std::unique_lock lock(mutex);
            if (!cv.wait_until(lock, deadline, [&] { return wakes != seen; })) {
                lock.unlock();
                (void)session->processEvents();
                return done();
            }
        }
    }

    bool idle() {
        return waitFor(
            [this] { return std::holds_alternative<SessionState::Idle>(session->state()); });
    }

    std::expected<Handled, SessionError> act(std::string_view line) {
        auto action = parseCommand(line, session->extensionNames());
        REQUIRE(action);
        return session->handle(*action);
    }
};

constexpr std::string_view kTwoTags = "MESSAGE REALTIME LOSE 1,2\n"
                                      "MESSAGE NOTE first\n"
                                      "MESSAGE REALTIME BEST 7,7\n"
                                      "MESSAGE NOTE second\n";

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

AnalysisView tableView(std::size_t rows) {
    AnalysisView view;
    view.depth = "7";
    for (std::size_t i = 0; i < rows; ++i) {
        view.rows.push_back({.rank     = std::to_string(i + 1),
                             .move     = "h8",
                             .score    = "+1",
                             .visits   = "-",
                             .winrate  = "-",
                             .drawrate = "-",
                             .pv       = "h8",
                             .line     = {}});
    }
    return view;
}

}  // namespace

TEST_CASE("cli14_session: a search keeps the latest CustomEvent per tag in first-seen order") {
    Rig r(replayFile("two.txt", kTwoTags));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    const auto& customs = r.session->customReports();
    REQUIRE(customs.size() == 2);
    CHECK(customs[0] ==
          CustomEvent{"realtime", {{"kind", std::string{"BEST"}}, {"at", gomo::Coord{7, 7}}}});
    CHECK(customs[1] == CustomEvent{"note", {{"text", std::string{"second"}}}});

    // A new search starts a fresh list: the replayed tags are listed once, not appended.
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    CHECK(r.session->customReports().size() == 2);
}

TEST_CASE("cli14_session: identify's about reply is never listed and keeps the list") {
    Rig r(replayFile("two.txt", kTwoTags));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    REQUIRE(r.session->identify());
    REQUIRE(r.waitFor([&] { return !r.session->engineName().empty(); }));
    REQUIRE(r.idle());
    const auto& customs = r.session->customReports();
    REQUIRE(customs.size() == 2);
    CHECK(customs[0].tag == "realtime");
    CHECK(customs[1].tag == "note");
    const AnalysisView view = makeAnalysisView(*r.session, std::nullopt);
    for (const CustomRow& row : view.custom) CHECK(row.tag != "about");
}

TEST_CASE("cli14_session: a restart clears the custom area") {
    Rig r(replayFile("two.txt", kTwoTags));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    REQUIRE_FALSE(r.session->customReports().empty());
    REQUIRE(r.session->restart());
    CHECK(r.session->customReports().empty());
    CHECK(makeAnalysisView(*r.session, std::nullopt).custom.empty());
}

TEST_CASE("cli14_view: rows show tag and fields, cells in letter form, engine text escaped") {
    Rig r(replayFile("escape.txt", "MESSAGE REALTIME BEST 7,7\n"
                                   "MESSAGE NOTE bad\x1B[2J end\n"));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    const AnalysisView view = makeAnalysisView(*r.session, std::nullopt);
    REQUIRE(view.custom.size() == 2);
    CHECK(view.custom[0].tag == "realtime");
    CHECK(view.custom[0].fields == "kind=BEST at=h8");
    CHECK(view.custom[1].tag == "note");
    CHECK(view.custom[1].fields == "text=bad\\x1B[2J end");
    CHECK(view.customHidden == 0);
}

TEST_CASE("cli14_view: tags past the cap are counted, not listed") {
    Rig r(replayFile("five.txt", "MESSAGE REALTIME BEST 7,7\n"
                                 "MESSAGE NOTE n\n"
                                 "MESSAGE C3 3\n"
                                 "MESSAGE C4 4\n"
                                 "MESSAGE C5 5\n"
                                 "MESSAGE C3 33\n"));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    REQUIRE(r.session->customReports().size() == 5);
    const AnalysisView view = makeAnalysisView(*r.session, std::nullopt);
    REQUIRE(view.custom.size() == kMaxCustomRows);
    CHECK(view.custom[2].tag == "c3");
    CHECK(view.custom[2].fields == "n=33");
    CHECK(view.custom[3].tag == "c4");
    CHECK(view.customHidden == 1);
}

TEST_CASE("cli14_panel: the custom area is drawn under the table only when there are rows") {
    AnalysisView view   = tableView(2);
    Lines        screen = text(gomo::cli::tui::renderAnalysisPanel(view, false), 50, 10);
    for (const std::string& line : screen) CHECK_FALSE(line.contains("custom"));

    view.custom = {{.tag = "realtime", .fields = "kind=BEST at=h8"},
                   {.tag = "note", .fields = "text=second"}};
    screen      = text(gomo::cli::tui::renderAnalysisPanel(view, false), 50, 10);
    CHECK(screen[0].contains("Analysis"));
    CHECK(screen[3].contains("  # move  score"));
    CHECK(screen[4].starts_with("│  1 h8"));
    CHECK(screen[5].starts_with("│  2 h8"));
    CHECK(screen[6].starts_with("│custom"));
    CHECK(screen[7].starts_with("│realtime  kind=BEST at=h8"));
    CHECK(screen[8].starts_with("│note  text=second"));
}

TEST_CASE("cli14_panel: a long table shrinks so the custom rows and the count stay in view") {
    AnalysisView view  = tableView(10);
    view.custom        = {{.tag = "realtime", .fields = "kind=BEST at=h8"}};
    view.customHidden  = 3;
    const Lines screen = text(gomo::cli::tui::renderAnalysisPanel(view, false), 50, 10);
    CHECK(screen[6].starts_with("│custom"));
    CHECK(screen[7].starts_with("│realtime  kind=BEST at=h8"));
    CHECK(screen[8].starts_with("│+3 more"));
    CHECK(screen[9].starts_with("╰"));
}
