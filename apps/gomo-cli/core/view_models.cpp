#include "core/view_models.hpp"

#include <cstddef>
#include <format>
#include <variant>

#include "core/coord_notation.hpp"

namespace gomo::cli {

BoardView makeBoardView(const Game& game) {
    const Position&    position = game.position();
    const BoardLayout& layout   = position.layout();
    BoardView          view;
    view.width      = position.width();
    view.height     = position.height();
    view.sideToMove = position.sideToMove();
    view.torus      = layout.torus;
    view.portals    = layout.portals;
    view.cells.assign(static_cast<std::size_t>(view.width) * static_cast<std::size_t>(view.height),
                      CellView::Empty);
    for (Coord c : layout.blocked) {
        view.cells[static_cast<std::size_t>(c.y) * static_cast<std::size_t>(view.width) +
                   static_cast<std::size_t>(c.x)] = CellView::Blocked;
    }
    for (const Move& move : position.moves()) {
        view.cells[static_cast<std::size_t>(move.coord.y) * static_cast<std::size_t>(view.width) +
                   static_cast<std::size_t>(move.coord.x)] =
            move.side == Side::Black ? CellView::Black : CellView::White;
    }
    if (!position.moves().empty()) view.lastMove = position.moves().back().coord;
    for (int x = 0; x < view.width; ++x) view.columnLabels.push_back(columnLetters(x));
    for (int y = 0; y < view.height; ++y) view.rowLabels.push_back(std::to_string(view.height - y));
    return view;
}

BoardView makeBoardView(const Game& game, const BoardOverlay& overlay) {
    BoardView  view = makeBoardView(game);
    const auto on   = [&view](Coord c) {
        return c.x >= 0 && c.y >= 0 && c.x < view.width && c.y < view.height;
    };
    if (overlay.cursor && on(*overlay.cursor)) view.cursor = overlay.cursor;
    if (overlay.bestMove && on(*overlay.bestMove)) view.bestMove = overlay.bestMove;
    // An off-board PV move ends the drawn line: the numbers after it would skip one.
    for (Coord c : overlay.pv) {
        if (!on(c)) break;
        view.pv.push_back(c);
    }
    return view;
}

MoveListView makeMoveListView(const Game& game) {
    MoveListView view;
    view.cursor      = game.ply();
    const int height = game.size().height;
    Side      side   = Side::Black;
    int       ply    = 0;
    for (Coord c : game.record()) {
        ++ply;
        view.moves.push_back(MoveEntry{.ply    = ply,
                                       .side   = side,
                                       .coord  = c,
                                       .label  = formatLetter(c, height),
                                       .undone = ply > view.cursor});
        side = opposite(side);
    }
    return view;
}

ConsoleKind consoleKind(LineKind kind) noexcept {
    switch (kind) {
    case LineKind::Sent: return ConsoleKind::Sent;
    case LineKind::Info: return ConsoleKind::Info;
    case LineKind::BestMove: return ConsoleKind::BestMove;
    case LineKind::Message: return ConsoleKind::Message;
    case LineKind::Error: return ConsoleKind::Error;
    case LineKind::Unparsed: return ConsoleKind::Unparsed;
    case LineKind::Custom: return ConsoleKind::Custom;
    }
    return ConsoleKind::Unparsed;
}

std::string_view consoleKindLabel(ConsoleKind kind) noexcept {
    switch (kind) {
    case ConsoleKind::Sent: return ">>";
    case ConsoleKind::Info: return "info";
    case ConsoleKind::BestMove: return "best";
    case ConsoleKind::Message: return "msg";
    case ConsoleKind::Error: return "err";
    case ConsoleKind::Unparsed: return "raw";
    case ConsoleKind::Custom: return "custom";
    case ConsoleKind::Closed: return "closed";
    }
    return "?";
}

std::string describeState(const SessionState::Variant& state) {
    struct Name {
        std::string operator()(const SessionState::Idle&) const { return "idle"; }
        std::string operator()(const SessionState::Searching&) const { return "searching"; }
        std::string operator()(const SessionState::Analyzing&) const { return "analyzing"; }
        std::string operator()(const SessionState::Busy&) const { return "busy"; }
        std::string operator()(const SessionState::Stopping&) const { return "stopping"; }
        std::string operator()(const SessionState::NoAnswer&) const { return "no answer"; }
        std::string operator()(const SessionState::Closed& closed) const {
            if (!closed.reason && !closed.exitStatus) return "closed";
            // describe() reads "engine closed (...), ...: engine restart"; the status bar
            // already says "engine" and shows the hint with the error.
            std::string text = describe(closed);
            text.erase(0, std::string_view{"engine "}.size());
            text.erase(text.size() - std::string_view{": engine restart"}.size());
            return text;
        }
    };
    return std::visit(Name{}, state);
}

std::string keyHints(Panel focus, bool commandLine) {
    if (commandLine) return "Enter run, Esc leave, Tab complete, Up/Down history";
    std::string panel;
    switch (focus) {
    case Panel::Board: panel = "arrows/hjkl move, Enter play, p best"; break;
    case Panel::MoveList: panel = "Up/Down select, Enter jump"; break;
    case Panel::Console: panel = "1-8 filter, Space pause, Up/Down/PgUp/PgDn scroll"; break;
    }
    return ": command, Tab focus, " + panel + ", u/r undo/redo, g go, s stop, q quit";
}

StatusView makeStatusView(const Session& session, std::string_view message, std::string_view notice,
                          Panel focus, bool commandLine) {
    const Game&                  game  = session.game();
    const SessionState::Variant& state = session.state();
    StatusView                   view;
    view.engine = session.engineName().empty() ? "engine" : "engine " + session.engineName();
    view.state  = describeState(state);
    view.down   = std::holds_alternative<SessionState::Closed>(state) ||
                std::holds_alternative<SessionState::NoAnswer>(state);
    view.rules =
        std::format("{}x{} {}", game.size().width, game.size().height, describeRules(game.rules()));
    view.side = game.position().sideToMove() == Side::Black ? "black to move" : "white to move";
    if (!message.empty()) {
        view.error = std::string{message};
    } else if (session.lastError()) {
        view.error = *session.lastError();
    }
    view.notice = std::string{notice};
    view.hints  = keyHints(focus, commandLine);
    return view;
}

}  // namespace gomo::cli
