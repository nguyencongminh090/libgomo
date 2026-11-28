#include "core/view_models.hpp"

#include <cstddef>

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

}  // namespace gomo::cli
