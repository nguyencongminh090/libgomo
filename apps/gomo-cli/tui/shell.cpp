#include "tui/shell.hpp"

#include <format>
#include <string>
#include <utility>
#include <variant>

#include "core/view_models.hpp"
#include "tui/panels.hpp"

namespace gomo::cli::tui {

using namespace ftxui;

namespace {

// Width of the move list panel: `> 225 O aa30 undone` plus the frame and scroll indicator.
constexpr int kMoveListWidth = 24;

// Placeholder state text until the CLI-07 status bar (StatusView) replaces it.
std::string stateText(const SessionState::Variant& state) {
    struct Name {
        std::string operator()(const SessionState::Idle&) const { return "idle"; }
        std::string operator()(const SessionState::Searching&) const { return "searching"; }
        std::string operator()(const SessionState::Analyzing&) const { return "analyzing"; }
        std::string operator()(const SessionState::Busy&) const { return "busy"; }
        std::string operator()(const SessionState::Stopping&) const { return "stopping"; }
        std::string operator()(const SessionState::NoAnswer&) const { return "no answer"; }
        std::string operator()(const SessionState::Closed& closed) const {
            return closed.exitStatus ? std::format("closed (exit {})", *closed.exitStatus)
                                     : std::string{"closed"};
        }
    };
    return std::visit(Name{}, state);
}

}  // namespace

Shell::Shell(Session& session, std::function<void()> quit)
    : session_(session), quit_(std::move(quit)),
      cursor_(session.game().size().width, session.game().size().height),
      selected_(session.game().ply()) {}

void Shell::drain() {
    // TODO(CLI-07): hand these items to the console panel; CLI-06 has no console, and the
    // session has already applied every item to its state.
    (void)session_.processEvents();
}

bool Shell::onEvent(const Event& event) {
    drain();
    if (event == Event::Custom) return true;  // a wake: the drain above was the work
    // Ctrl-C is handled here, so FTXUI does not raise SIGINT past the session's destructor.
    if (event == Event::CtrlC || event == Event::Character('q')) {
        if (quit_) quit_();
        return true;
    }
    if (event == Event::Tab || event == Event::TabReverse) {
        focus_ = nextPanel(focus_, event == Event::Tab ? 1 : -1);
        return true;
    }
    // Board and engine keys that work from every panel; the CLI-07 command line types them.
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
    }
    return false;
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

void Shell::dispatch(const Action& action) {
    auto handled = session_.handle(action);
    if (!handled) {
        message_ = handled.error().text;
        return;
    }
    message_.clear();
    // Save and load arrive with the CLI-07 command line; quit is the only shell action here.
    if (*handled == Handled::Shell && std::holds_alternative<Quit>(action) && quit_) quit_();
    followGame();
}

void Shell::followGame() { selected_ = session_.game().ply(); }

Element Shell::statusLine() const {
    const std::string& error =
        message_.empty() && session_.lastError() ? *session_.lastError() : message_;
    std::string line = "engine: " + stateText(session_.state());
    if (!error.empty()) line += " | " + error;
    line += " | Tab focus, arrows/hjkl, Enter play, u/r undo/redo, g go, s stop, p best, q quit";
    return text(line);
}

Element Shell::render() {
    const Game& game = session_.game();
    cursor_.resize(game.size().width, game.size().height);
    const int plies = static_cast<int>(game.record().size());
    selected_       = stepSelection(selected_, 0, plies);

    const BoardOverlay overlay{
        .cursor = cursor_.coord(), .bestMove = session_.bestMove(), .pv = session_.shownPv()};
    Element board = renderBoardPanel(makeBoardView(game, overlay), focus_ == Panel::Board);
    Element moves =
        renderMoveListPanel(makeMoveListView(game), selected_, focus_ == Panel::MoveList) |
        size(WIDTH, EQUAL, kMoveListWidth);
    return vbox({hbox({std::move(board), std::move(moves) | yflex}) | flex, statusLine()});
}

}  // namespace gomo::cli::tui
