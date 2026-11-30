// EP-10: gomo-cli on profile frames, `doc` text and the standard tags. The session runs against
// the fake engine replaying lines during a search (the test thread plays the UI thread, as in
// custom_panel_test.cpp), wired as main.cpp wires it: loadExtensionFile, the Gomocup terminal
// drop, gomocupExtensionParser and setExtensionFrames.
#include <doctest.h>

#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <algorithm>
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
#include "core/extension_file.hpp"
#include "core/game.hpp"
#include "core/session.hpp"
#include "core/standard_tags.hpp"
#include "core/view_models.hpp"
#include "gomo/gomocup/gomocup_profile.hpp"
#include "tui/panels.hpp"
#include "wiring/engine_stack.hpp"
#include "wiring/gomocup_protocol.hpp"

using namespace std::chrono_literals;
using gomo::Coord;
using gomo::CustomEvent;
using gomo::Limits;
using gomo::Value;
using namespace gomo::cli;

namespace {

using Lines = std::vector<std::string>;

constexpr std::string_view kExt = R"(# EP-10 profile
parse cell regex="^MESSAGE CELL (\d+,\d+) (\w+)$" fields=at:coord,what:string
map cell custom:gomo.cell coord=at label=what
parse stat regex="^MESSAGE STAT (\w+) (\d+)$" fields=k:string,v:int
map stat custom:gomo.status key=k value=v
parse prog regex="^MESSAGE PROG (\d+)/(\d+) (.*)$" fields=done:int,total:int,text:string
map prog custom:gomo.progress
parse note regex="^MESSAGE NOTE (.*)$" fields=text:string
frame block open="^MESSAGE BLOCK$" close="^MESSAGE ENDBLOCK$"
command vcn name=YXVCN args=int setup=position until=terminal|error
doc vcn VCN search, depth 2..4
)";

// Writes a replay file for the fake engine: its lines are printed after the first `OK`.
std::string replayFile(std::string_view name, std::string_view body) {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("gomo_ep10_" +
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
        REQUIRE(loadExtensionFile("t.ext", kExt, ext).empty());
        REQUIRE(gomo::dropGomocupTerminalShapes(ext.profile).empty());
        EngineStackOptions options;
        options.process.program = GOMO_FAKE_GOMOCUP;
        options.process.args    = {"--replay", replay};
        options.deadline.grace  = 300ms;
        auto parser             = gomocupExtensionParser(ext.profile);
        REQUIRE(parser.has_value());
        options.extraParser = std::move(*parser);
        REQUIRE(setExtensionFrames(ext.profile, options).empty());
        REQUIRE(options.frames.framer.kindCount() == 1);
        auto game = Game::create();
        REQUIRE(game);
        game->setLimits(Limits{.turnTime = 5000ms});
        session =
            std::make_unique<Session>(std::move(*game), queue, gomocupFactory(std::move(options)));
        session->setExtensions(ext.profile.commands);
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

bool hasLine(const Lines& lines, std::string_view part) {
    return std::ranges::any_of(lines, [part](const std::string& l) { return l.contains(part); });
}

const CustomEvent* findTag(const std::vector<CustomEvent>& events, std::string_view tag) {
    auto it = std::ranges::find(events, tag, &CustomEvent::tag);
    return it == events.end() ? nullptr : &*it;
}

constexpr std::string_view kTags = "MESSAGE CELL 1,2 lose\n"
                                   "MESSAGE STAT hash 10\n"
                                   "MESSAGE CELL 7,7 best\n"
                                   "MESSAGE STAT nps 500\n"
                                   "MESSAGE CELL 1,2 win\n"
                                   "MESSAGE STAT hash 40\n"
                                   "MESSAGE PROG 3/10 v\x1b"
                                   "cf\n"
                                   "MESSAGE NOTE plain\n";

}  // namespace

TEST_CASE("ep10_frames a frame printed during a search reaches the session as one event") {
    Rig r(replayFile("frame.txt", "MESSAGE NOTE before\n"
                                  "MESSAGE BLOCK\n"
                                  "MESSAGE row one\n"
                                  "MESSAGE row two\n"
                                  "MESSAGE ENDBLOCK\n"));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    const auto& customs = r.session->customReports();
    const auto* block   = findTag(customs, "block");
    REQUIRE(block != nullptr);
    CHECK(*block == CustomEvent{"block",
                                {{"open", Value{std::string{"MESSAGE BLOCK"}}},
                                 {"lines", Value{std::string{"MESSAGE row one\nMESSAGE row two"}}},
                                 {"close", Value{std::string{"MESSAGE ENDBLOCK"}}}}});
    REQUIRE(findTag(customs, "note") != nullptr);
    // The custom row shows the joined lines escaped, on one line.
    const AnalysisView view = makeAnalysisView(*r.session, std::nullopt);
    const auto         row  = std::ranges::find(view.custom, std::string{"block"}, &CustomRow::tag);
    REQUIRE(row != view.custom.end());
    CHECK(row->fields.contains("lines=MESSAGE row one\\x0AMESSAGE row two"));
}

TEST_CASE("ep10_frames a frame cut short by the move reaches the session line by line") {
    Rig r(replayFile("cut.txt", "MESSAGE BLOCK\n"
                                "MESSAGE NOTE inside\n"));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    const auto& customs = r.session->customReports();
    CHECK(findTag(customs, "block") == nullptr);
    const auto* note = findTag(customs, "note");
    REQUIRE(note != nullptr);
    CHECK(*note == CustomEvent{"note", {{"text", Value{std::string{"inside"}}}}});
    CHECK(r.session->lastResult().has_value());
}

TEST_CASE("ep10_frames setExtensionFrames gives Gomocup the frames and reports them elsewhere") {
    Extensions ext;
    REQUIRE(loadExtensionFile("t.ext", kExt, ext).empty());
    EngineStackOptions gomocup;
    CHECK(setExtensionFrames(ext.profile, gomocup).empty());
    CHECK(gomocup.frames.framer.kindCount() == 1);
    for (Protocol protocol : {Protocol::Gtp, Protocol::KataGomo}) {
        EngineStackOptions other;
        other.protocol = protocol;
        CHECK(
            setExtensionFrames(ext.profile, other) ==
            std::vector<std::string>{"t.ext:9: frame 'block' needs the Gomocup protocol; ignored"});
        CHECK(other.frames.framer.kindCount() == 0);
    }
    Extensions none;
    REQUIRE(loadExtensionFile("n.ext", "parse note regex=^N\n", none).empty());
    EngineStackOptions gtp;
    gtp.protocol = Protocol::Gtp;
    CHECK(setExtensionFrames(none.profile, gtp).empty());
}

TEST_CASE("ep10_tags standard events are kept per cell and per key, not as custom rows") {
    Rig r(replayFile("tags.txt", kTags));
    REQUIRE(r.act("go"));
    REQUIRE(r.idle());
    const StandardReports& standard = r.session->standardReports();
    CHECK(standard.cells ==
          std::vector<CellNote>{{Coord{1, 2}, "win", std::nullopt}, {Coord{7, 7}, "best", {}}});
    CHECK(standard.status == std::vector<StatusField>{{"hash", Value{std::int64_t{40}}},
                                                      {"nps", Value{std::int64_t{500}}}});
    CHECK(standard.progress == Progress{3, std::int64_t{10},
                                        "v\x1b"
                                        "cf"});
    const auto& customs = r.session->customReports();
    REQUIRE(customs.size() == 1);
    CHECK(customs[0].tag == "note");

    const AnalysisView view = makeAnalysisView(*r.session, std::nullopt);
    CHECK(view.notes == std::vector<std::string>{"b13 win", "h8 best"});
    CHECK(view.engineStatus == "hash=40  nps=500");
    CHECK(view.progress == "3/10 (30%) v\\x1Bcf");
    const Lines shown = text(tui::renderAnalysisPanel(view, false, false), 60, 24);
    CHECK(hasLine(shown, "status  hash=40  nps=500"));
    CHECK(hasLine(shown, "progress  3/10 (30%) v\\x1Bcf"));
    CHECK(hasLine(shown, "b13 win"));
    CHECK_FALSE(hasLine(shown, "gomo."));

    // A request starts with no reports; the replay then sends them again.
    REQUIRE(r.act("go"));
    CHECK(r.session->standardReports().empty());
    REQUIRE(r.idle());
    CHECK(r.session->standardReports().cells.size() == 2);
}

TEST_CASE("ep10_tags StandardReports keeps the latest, claims every gomo. tag") {
    StandardReports reports;
    CHECK(reports.add(CustomEvent{
        "gomo.cell", {{"coord", Value{Coord{0, 0}}}, {"value", Value{std::int64_t{5}}}}}));
    CHECK(reports.add(CustomEvent{"gomo.cell", {{"label", Value{std::string{"no coord"}}}}}));
    CHECK(reports.add(CustomEvent{"gomo.status", {{"key", Value{std::string{"k"}}}}}));
    CHECK(reports.add(CustomEvent{"gomo.progress", {{"done", Value{std::int64_t{1}}}}}));
    CHECK(reports.add(CustomEvent{"gomo.progress", {{"done", Value{std::int64_t{2}}}}}));
    CHECK(reports.add(CustomEvent{"gomo.future", {}}));
    CHECK_FALSE(reports.add(CustomEvent{"vcf", {}}));
    CHECK(reports.cells == std::vector<CellNote>{{Coord{0, 0}, "", Value{std::int64_t{5}}}});
    CHECK(reports.status.empty());  // no value: dropped
    CHECK(reports.progress == Progress{2, std::nullopt, ""});
    reports.clear();
    CHECK(reports.empty());
}

TEST_CASE("ep10_tags cell notes are marked on empty cells only") {
    auto game = Game::create();
    REQUIRE(game);
    REQUIRE(game->play(Coord{7, 7}));
    const BoardOverlay overlay{
        .cursor   = std::nullopt,
        .bestMove = Coord{8, 8},
        .pv       = {Coord{9, 9}},
        .notes    = {{Coord{1, 2}, "win", {}},
                     {Coord{9, 9}, "pv", {}},
                     {Coord{7, 7}, "stone", {}},
                     {Coord{8, 8}, "best", {}},
                     {Coord{2, 2}, "", {}},
                     {Coord{3, 3}, "\x1b[", {}},
                     {Coord{40, 40}, "off", {}}},
    };
    const BoardView view = makeBoardView(*game, overlay);
    CHECK(view.notes == std::vector<std::pair<Coord, char>>{{Coord{1, 2}, 'w'},
                                                            {Coord{9, 9}, 'p'},
                                                            {Coord{7, 7}, 's'},
                                                            {Coord{8, 8}, 'b'},
                                                            {Coord{2, 2}, '!'},
                                                            {Coord{3, 3}, '['}});
    const Lines shown = text(renderBoardPanel(view, false, tui::BoardTheme::Ascii), 60, 20);
    // Row 13 (y = 2): `w` at b13 and `!` at c13; row 8 keeps the stone and the best move.
    const auto row = [&shown](std::string_view label) {
        auto it = std::ranges::find_if(shown, [label](const std::string& l) {
            return l.find(label) != std::string::npos && l.find(label) < 4;
        });
        return it == shown.end() ? std::string{} : *it;
    };
    CHECK(row("13").contains(" w  ! "));
    CHECK(row(" 8").contains("[X]"));
    CHECK_FALSE(row(" 8").contains(" s "));
    CHECK_FALSE(row(" 7").contains(" b "));
    CHECK(row(" 7").contains(" * "));
    // Row 6 (y = 9): the PV number wins over the note.
    CHECK(row(" 6").contains(" 1 "));
    CHECK_FALSE(row(" 6").contains(" p "));
}

TEST_CASE("ep10_help an extension command's help line carries its doc") {
    Extensions ext;
    REQUIRE(loadExtensionFile("t.ext", kExt, ext).empty());
    const auto* vcn = ext.profile.find("vcn");
    REQUIRE(vcn != nullptr);
    CHECK(extensionHelp(*vcn) == "vcn <int> -- VCN search, depth 2..4");
    gomo::profile::CommandDef bare{.name = "mark", .head = "YXMARK"};
    bare.args = {gomo::profile::ArgType::Int, gomo::profile::ArgType::Coords};
    CHECK(extensionHelp(bare) == "mark <int> <coords>...");

    const std::vector<std::string> names{"vcn"};
    const Lines shown = text(tui::renderHelpOverlay(names, "vcn", extensionHelp(*vcn)), 100, 30);
    CHECK(hasLine(shown, "Topic: vcn <int> -- VCN search, depth 2..4"));
    // A built-in topic keeps its own line.
    CHECK(hasLine(text(tui::renderHelpOverlay(names, "stop", "ignored"), 100, 30),
                  "Topic: stop -- stop the running search or command"));
}

TEST_CASE("ep10_help intended difference: frame, map and doc lines now load in gomo-cli") {
    // Before EP-07 each was `unknown definition '<head>' (command, parse, rule, layout)`.
    Extensions ext;
    CHECK(loadExtensionFile("t.ext",
                            "parse r regex=\"^R (.*)$\" fields=t:string\n"
                            "frame f open=^A close=^B\n"
                            "map r message text=t\n"
                            "command c name=C\n"
                            "doc c a doc\n",
                            ext)
              .empty());
    CHECK(ext.profile.findShape("r")->map.target == gomo::profile::Target::Message);
    CHECK(ext.profile.frames.size() == 1);
    CHECK(ext.profile.find("c")->doc == "a doc");
    // Any other head is still unknown; the hint now names every head.
    Extensions other;
    const auto errors = loadExtensionFile("t.ext", "bogus x\n", other);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].message() ==
          "t.ext:1: unknown definition 'bogus' (command, parse, frame, map, doc, rule, layout)");
}
