#include "tui/shell.hpp"

#include <format>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <variant>

#include "core/extension_file.hpp"
#include "core/text_escape.hpp"
#include "core/view_models.hpp"
#include "tui/panels.hpp"

namespace gomo::cli::tui {

using namespace ftxui;

namespace {

// Width of the move list panel: `> 225 O aa30 undone` plus the frame and scroll indicator.
constexpr int kMoveListWidth = 24;

// Height of the analysis panel: summary, best line, status, header and ten multi-PV rows.
constexpr int kAnalysisHeight = 16;

// Width below which the three-column layout switches to a vertical fallback.
constexpr int kNarrowTerminalWidth = 96;

// Console rows handed to the panel per frame; more than any terminal shows, few enough to draw.
constexpr std::size_t kConsoleRows = 500;

}  // namespace

Shell::Shell(Session& session, std::function<void()> quit, std::function<void()> wake,
             FileIo fileIo)
    : session_(session), quit_(std::move(quit)), wake_(std::move(wake)), fileIo_(std::move(fileIo)),
      cursor_(session.game().size().width, session.game().size().height),
      selected_(session.game().ply()) {}

void Shell::drain() {
    // The session has already applied every item to its state; the console shows them all.
    for (const QueueItem& item : session_.processEvents()) console_.append(item);
}

bool Shell::onEvent(const Event& event) {
    drain();
    // Any event after the "restarting" frame runs the restart first: usually the wake render()
    // posted, but a key read in the same pass comes after the frame too and then acts on the new
    // engine. The drain above applied the old generation's last items while it was current.
    if (restartFramed_ && session_.restartRequested()) performRestart();
    if (event == Event::Custom) return true;  // a wake: the drain above was the work
    // Ctrl-C is handled here, so FTXUI does not raise SIGINT past the session's destructor.
    if (event == Event::CtrlC) {
        quit();
        return true;
    }
    // While the help overlay is open, swallow all keys except Esc/?/q so nothing fires underneath.
    if (helpOpen_) {
        if (event == Event::Escape || event == Event::Character('?') ||
            event == Event::Character('q')) {
            helpOpen_ = false;
            helpTopic_.clear();
        }
        return true;
    }
    // Before every single-key binding: typed text belongs to the command line (CLI-06 Evidence).
    if (commandActive_) return onCommandKey(event);
    if (event.is_mouse()) return onMouse(event);
    if (event == Event::Character('?')) {
        helpOpen_ = true;
        helpTopic_.clear();
        return true;
    }
    if (event == Event::Character(':')) {
        commandActive_ = true;
        commandLine_.clear();
        return true;
    }
    if (event == Event::Character('q')) {
        quit();
        return true;
    }
    if (event == Event::Character('a')) {
        focus_ = Panel::Analysis;
        return true;
    }
    if (event == Event::Character('m')) {
        toggleMoveList();
        return true;
    }
    if (event == Event::Character('c')) {
        toggleConsole();
        return true;
    }
    if (event == Event::Tab || event == Event::TabReverse) {
        const auto panels = visiblePanels();
        focus_            = nextPanel(focus_, event == Event::Tab ? 1 : -1, panels);
        return true;
    }
    // Board and engine keys that work from every panel.
    const std::pair<Event, Action> global[] = {{Event::Character('u'), Undo{}},
                                               {Event::Character('r'), Redo{}},
                                               {Event::Character('g'), Go{}},
                                               {Event::Character('s'), Stop{}}};
    for (const auto& [key, action] : global) {
        if (event != key) continue;
        dispatch(action);
        return true;
    }
    switch (focus_) {
    case Panel::Board: return onBoardKey(event);
    case Panel::MoveList: return onMoveListKey(event);
    case Panel::Console: return onConsoleKey(event);
    case Panel::Analysis: return onAnalysisKey(event);
    }
    return false;
}

bool Shell::onCommandKey(const Event& event) {
    if (event == Event::Escape) {
        commandActive_ = false;
        commandLine_.clear();
        return true;
    }
    if (event == Event::Return) {
        if (commandLine_.text().find_first_not_of(' ') == std::string::npos) {
            commandActive_ = false;
            commandLine_.clear();
            return true;
        }
        // A parse error keeps the line open with the error under it; nothing reaches the session.
        auto action = commandLine_.submit(session_.extensionNames());
        if (!action) return true;
        commandActive_ = false;
        dispatch(*action);
        return true;
    }
    if (event == Event::Tab) {
        (void)commandLine_.complete(session_.extensionNames());
        return true;
    }
    if (event == Event::ArrowUp) {
        (void)commandLine_.previous();
        return true;
    }
    if (event == Event::ArrowDown) {
        (void)commandLine_.next();
        return true;
    }
    if (event == Event::ArrowLeft) {
        (void)commandLine_.moveLeft();
        return true;
    }
    if (event == Event::ArrowRight) {
        (void)commandLine_.moveRight();
        return true;
    }
    if (event == Event::Home) {
        (void)commandLine_.moveHome();
        return true;
    }
    if (event == Event::End) {
        (void)commandLine_.moveEnd();
        return true;
    }
    if (event == Event::Delete) {
        (void)commandLine_.eraseForward();
        return true;
    }
    if (event == Event::CtrlW) {
        (void)commandLine_.eraseWord();
        return true;
    }
    if (event == Event::CtrlU) {
        (void)commandLine_.clearLine();
        return true;
    }
    if (event == Event::Backspace) {
        // Backspace on an empty line leaves it, like Esc.
        if (commandLine_.text().empty()) {
            commandActive_ = false;
        } else {
            (void)commandLine_.erase();
        }
        return true;
    }
    if (event.is_character()) commandLine_.insert(event.character());
    return true;  // every other key is swallowed, never reaching the global bindings
}

bool Shell::onBoardKey(const Event& event) {
    struct Step {
        Event arrow;
        Event vi;
        int   dx;
        int   dy;
    };
    const Step steps[] = {{Event::ArrowLeft, Event::Character('h'), -1, 0},
                          {Event::ArrowRight, Event::Character('l'), 1, 0},
                          {Event::ArrowUp, Event::Character('k'), 0, -1},
                          {Event::ArrowDown, Event::Character('j'), 0, 1}};
    for (const Step& step : steps) {
        if (event != step.arrow && event != step.vi) continue;
        cursor_.move(step.dx, step.dy);
        return true;
    }
    if (event == Event::Return) {
        dispatch(cursor_.play());
        return true;
    }
    if (event == Event::Character('p')) {  // `play best` (planning "Features": key p)
        dispatch(PlayBest{});
        return true;
    }
    return false;
}

bool Shell::onMoveListKey(const Event& event) {
    const int plies = static_cast<int>(session_.game().record().size());
    int       step  = 0;
    if (event == Event::ArrowUp || event == Event::Character('k')) step = -1;
    if (event == Event::ArrowDown || event == Event::Character('j')) step = 1;
    if (event == Event::Home) step = -plies - 1;
    if (event == Event::End) step = plies + 1;
    if (step != 0) {
        selected_ = stepSelection(selected_, step, plies);
        return true;
    }
    if (event == Event::Return) {
        auto jumped = session_.jumpTo(selected_);
        message_    = jumped ? std::string{} : jumped.error().text;
        followGame();
        return true;
    }
    return false;
}

bool Shell::onConsoleKey(const Event& event) {
    // Digits 1..8 toggle the kinds in ConsoleKind order, as numbered on the filter bar.
    if (event.is_character() && event.character().size() == 1) {
        const char c = event.character().front();
        if (c >= '1' && c < static_cast<char>('1' + kConsoleKinds)) {
            console_.toggle(static_cast<ConsoleKind>(c - '1'));
            return true;
        }
    }
    if (event == Event::Character(' ')) {
        console_.setPaused(!console_.paused());
        return true;
    }
    if (event == Event::End) {
        console_.setPaused(false);
        return true;
    }
    int rows = 0;
    if (event == Event::ArrowUp || event == Event::Character('k')) rows = 1;
    if (event == Event::ArrowDown || event == Event::Character('j')) rows = -1;
    if (event == Event::PageUp) rows = 10;
    if (event == Event::PageDown) rows = -10;
    if (rows == 0) return false;
    console_.scroll(rows);
    return true;
}

bool Shell::onAnalysisKey(const Event& event) {
    const auto&       candidates = session_.analysis().candidates();
    const std::size_t rows       = candidates.size();
    if (event == Event::Return) {
        if (!session_.analysisCurrent()) {
            message_ = "report is not for the current position";
            return true;
        }
        const auto idx = stepRow(analysisRow_, 0, rows);
        if (idx && candidates[*idx].move) {
            const Coord c = *candidates[*idx].move;
            dispatch(Play{CoordSpec{.form = CoordSpec::Form::Xy, .column = c.x, .row = c.y}});
        }
        return true;
    }
    int step = 0;
    if (event == Event::ArrowUp || event == Event::Character('k')) step = -1;
    if (event == Event::ArrowDown || event == Event::Character('j')) step = 1;
    if (event == Event::Home) {
        analysisRow_ = rows == 0 ? std::nullopt : std::optional<std::size_t>{0};
        return true;
    }
    if (event == Event::End) {
        analysisRow_ = stepRow(std::nullopt, -1, rows);
        return true;
    }
    if (step == 0) return false;
    analysisRow_ = stepRow(analysisRow_, step, rows);
    return true;
}

bool Shell::onMouse(const Event& event) {
    Event        copy  = event;
    const Mouse& mouse = copy.mouse();
    if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return false;
    const int mx = mouse.x;
    const int my = mouse.y;
    if (boardBox_.Contain(mx, my)) {
        focus_           = Panel::Board;
        const Game& game = session_.game();
        const int label  = static_cast<int>(std::to_string(std::max(game.size().height, 1)).size());
        const int x0     = boardBox_.x_min + 1 + label + 1;
        const int y0     = boardBox_.y_min + 2;
        if (mx >= x0 && my >= y0) {
            const int cx = (mx - x0) / 3;
            const int cy = my - y0;
            if (cx >= 0 && cx < game.size().width && cy >= 0 && cy < game.size().height) {
                const Coord target{cx, cy};
                if (cursor_.coord() == target) {
                    dispatch(cursor_.play());
                } else {
                    cursor_.move(cx - cursor_.coord().x, cy - cursor_.coord().y);
                }
            }
        }
        return true;
    }
    if (showMoves_ && movesBox_.Contain(mx, my)) {
        focus_          = Panel::MoveList;
        const int row   = my - (movesBox_.y_min + 1);
        const int plies = static_cast<int>(session_.game().record().size());
        if (row >= 0 && row <= plies) selected_ = row;
        return true;
    }
    if (showConsole_ && consoleBox_.Contain(mx, my)) {
        focus_ = Panel::Console;
        return true;
    }
    if (analysisBox_.Contain(mx, my)) {
        focus_                = Panel::Analysis;
        const auto analysis   = makeAnalysisView(session_, analysisRow_);
        const int  statusRows = analysis.status.empty() ? 0 : 1;
        const int  y0         = analysisBox_.y_min + 4 + statusRows;
        if (my >= y0) {
            const auto idx = static_cast<std::size_t>(my - y0);
            if (idx < analysis.rows.size()) analysisRow_ = idx;
        }
        return true;
    }
    return false;
}

void Shell::dispatch(const Action& action) {
    notice_.clear();
    if (wake_ && std::holds_alternative<EngineRestart>(action)) {
        // CLI-16: only marked here; render() draws "restarting" and wakes the loop, onEvent()
        // restarts. A second restart before that is the same one: the old stack goes once.
        message_.clear();
        if (!session_.restartRequested()) {
            session_.requestRestart();
            restartFramed_ = false;
        }
        return;
    }
    auto handled = session_.handle(action);
    if (!handled) {
        message_ = handled.error().text;
        return;
    }
    message_.clear();
    // CLI-05 leaves ABOUT to the UI: a fresh engine is asked its name before the user can act.
    if (std::holds_alternative<EngineRestart>(action)) (void)session_.identify();
    if (*handled == Handled::Shell) runShellAction(action);
    followGame();
}

void Shell::quit() {
    // FTXUI keeps running queued tasks after the exit closure, so the wake render() posted may
    // still arrive: with the mark gone it finds nothing to do, and main closes the old engine.
    session_.cancelRestart();
    restartFramed_ = false;
    if (quit_) quit_();
}

void Shell::performRestart() {
    restartFramed_ = false;
    // Session::restart keeps the planning's teardown: the old stack (transport first) goes, then
    // nextGeneration(), then the new stack; it clears the mark either way.
    if (auto restarted = session_.restart(); !restarted) {
        message_ = restarted.error().text;
        return;
    }
    message_.clear();
    (void)session_.identify();
}

void Shell::runShellAction(const Action& action) {
    if (std::holds_alternative<Quit>(action)) {
        quit();
        return;
    }
    if (const auto* help = std::get_if<Help>(&action)) {
        helpOpen_  = true;
        helpTopic_ = help->topic.value_or(std::string{});
        return;
    }
    if (const auto* save = std::get_if<Save>(&action)) {
        auto script = session_.game().save();
        if (!script) {
            message_ = "save: " + script.error().text;
            return;
        }
        bool ok = false;
        if (fileIo_.write) {
            ok = fileIo_.write(save->path, *script);
        } else {
            std::ofstream out(save->path, std::ios::binary | std::ios::trunc);
            out << *script;
            out.close();
            ok = static_cast<bool>(out);
        }
        if (!ok) {
            message_ = "save: cannot write " + save->path;
            return;
        }
        notice_ = "saved " + save->path;
        return;
    }
    if (const auto* load = std::get_if<Load>(&action)) {
        std::optional<std::string> script;
        if (fileIo_.read) {
            script = fileIo_.read(load->path);
        } else {
            std::ifstream in(load->path, std::ios::binary);
            if (in) script = std::string{std::istreambuf_iterator<char>{in}, {}};
        }
        if (!script) {
            message_ = "load: cannot read " + load->path;
            return;
        }
        if (auto loaded = session_.loadScript(*script); !loaded) {
            message_ = std::format("load: line {}: {}", loaded.error().line, loaded.error().text);
            return;
        }
        notice_ = "loaded " + load->path;
    }
}

void Shell::followGame() { selected_ = session_.game().ply(); }

std::vector<Panel> Shell::visiblePanels() const {
    std::vector<Panel> panels;
    for (Panel p : kShellPanelOrder) {
        if (p == Panel::MoveList && !showMoves_) continue;
        if (p == Panel::Console && !showConsole_) continue;
        panels.push_back(p);
    }
    return panels;
}

void Shell::toggleMoveList() {
    showMoves_ = !showMoves_;
    if (!showMoves_ && focus_ == Panel::MoveList) {
        const auto panels = visiblePanels();
        focus_            = nextPanel(Panel::Board, 1, panels);
    }
}

void Shell::toggleConsole() {
    showConsole_ = !showConsole_;
    if (!showConsole_ && focus_ == Panel::Console) {
        const auto panels = visiblePanels();
        focus_            = nextPanel(Panel::Analysis, 0, panels);
    }
}

Element Shell::render(int terminalWidth) {
    const Game& game = session_.game();
    cursor_.resize(game.size().width, game.size().height);
    const int plies = static_cast<int>(game.record().size());
    selected_       = stepSelection(selected_, 0, plies);

    const AnalysisView analysis = makeAnalysisView(session_, analysisRow_);
    // F2: while the analysis panel has the focus, the selected row's line replaces the best one.
    const bool         preview = focus_ == Panel::Analysis && !analysis.preview.empty();
    const BoardOverlay overlay{.cursor   = cursor_.coord(),
                               .bestMove = session_.bestMove(),
                               .pv       = preview ? analysis.preview : session_.shownPv(),
                               .notes    = session_.analysisCurrent()
                                               ? session_.standardReports().cells
                                               : std::vector<CellNote>{}};
    Element            board =
        renderBoardPanel(makeBoardView(game, overlay), focus_ == Panel::Board, boardTheme_) |
        reflect(boardBox_);
    Element analysisEl =
        renderAnalysisPanel(analysis, focus_ == Panel::Analysis, true) | reflect(analysisBox_);

    Element side;
    if (showConsole_) {
        Element console =
            renderConsolePanel(console_.makeView(kConsoleRows), focus_ == Panel::Console) |
            reflect(consoleBox_);
        side = vbox({std::move(console) | flex,
                     std::move(analysisEl) | size(HEIGHT, LESS_THAN, kAnalysisHeight)});
    } else {
        consoleBox_ = {};
        side        = std::move(analysisEl) | flex;
    }

    const bool narrow = terminalWidth > 0 && terminalWidth < kNarrowTerminalWidth;
    Element    body;
    if (narrow) {
        Elements stack{std::move(board)};
        if (showMoves_) {
            Element moves =
                renderMoveListPanel(makeMoveListView(game), selected_, focus_ == Panel::MoveList) |
                size(WIDTH, EQUAL, kMoveListWidth) | reflect(movesBox_);
            stack.push_back(hbox({std::move(moves) | yflex, std::move(side) | flex}) | flex);
        } else {
            movesBox_ = {};
            stack.push_back(std::move(side) | flex);
        }
        body = vbox(std::move(stack)) | flex;
    } else {
        Elements cols{std::move(board)};
        if (showMoves_) {
            Element moves =
                renderMoveListPanel(makeMoveListView(game), selected_, focus_ == Panel::MoveList) |
                size(WIDTH, EQUAL, kMoveListWidth) | reflect(movesBox_);
            cols.push_back(std::move(moves) | yflex);
        } else {
            movesBox_ = {};
        }
        cols.push_back(std::move(side) | flex);
        body = hbox(std::move(cols)) | flex;
    }

    Elements rows{std::move(body)};
    if (commandActive_) {
        rows.push_back(renderCommandLine(commandLine_.text(), commandLine_.error(),
                                         commandLine_.candidates(), commandLine_.cursor()));
    }
    const StatusView status = makeStatusView(session_, message_, notice_, focus_, commandActive_);
    rows.push_back(renderStatusBar(status, !splitFooter_));
    if (splitFooter_) rows.push_back(renderFooter(status));
    // CLI-16: the wake is posted from inside the frame on purpose. FTXUI v7.0.3 RunOnce runs
    // task_runner.RunUntilIdle() and then Draw(); RunUntilIdle also runs tasks posted while it
    // runs, so a wake posted from the Return key would restart before any frame. Draw() calls
    // Render() (here), then writes and flushes the frame; an event posted now waits for the next
    // RunOnce. An Event, not a Closure: only an event makes HandleTask invalidate the frame, so
    // the new engine's status is drawn right after the restart. Once per mark: FTXUI and tests
    // may render more than once.
    if (wake_ && session_.restartRequested() && !restartFramed_) {
        restartFramed_ = true;
        wake_();
    }
    Element root = vbox(std::move(rows));
    if (helpOpen_) {
        const auto*       def = session_.extension(helpTopic_);
        const std::string extensionDetail =
            def ? escapeControls(extensionHelp(*def)) : std::string{};
        root = dbox(
            {std::move(root),
             renderHelpOverlay(session_.extensionNames(), helpTopic_, extensionDetail) | center});
    }
    return root;
}

}  // namespace gomo::cli::tui
