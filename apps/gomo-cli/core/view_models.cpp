#include "core/view_models.hpp"

#include <cstddef>
#include <format>
#include <variant>

#include "core/coord_notation.hpp"
#include "core/text_escape.hpp"
#include "gomo/core/value.hpp"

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
    for (const CellNote& note : overlay.notes) {
        if (!on(note.coord)) continue;
        const auto shown =
            std::ranges::find_if(note.label, [](char ch) { return ch > ' ' && ch < '\x7f'; });
        view.notes.emplace_back(note.coord, shown == note.label.end() ? '!' : *shown);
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
    case Panel::Analysis: panel = "Up/Down select a line, the board previews it"; break;
    }
    return ": command, Tab focus, " + panel +
           ", m/c panels, a analysis, u/r undo/redo, g go, s stop, q quit";
}

StatusView makeStatusView(const Session& session, std::string_view message, std::string_view notice,
                          Panel focus, bool commandLine) {
    const Game&                  game  = session.game();
    const SessionState::Variant& state = session.state();
    StatusView                   view;
    view.engine = session.engineName().empty() ? "engine" : "engine " + session.engineName();
    // CLI-16: the old engine's state no longer matters once its restart is due; the old name
    // stays until restart() clears it.
    const bool restarting = session.restartRequested();
    view.state            = restarting ? std::string{"restarting"} : describeState(state);
    view.down             = !restarting && (std::holds_alternative<SessionState::Closed>(state) ||
                                std::holds_alternative<SessionState::NoAnswer>(state));
    view.rules =
        std::format("{}x{} {}", game.size().width, game.size().height, describeRules(game.rules()));
    view.side = game.position().sideToMove() == Side::Black ? "black to move" : "white to move";
    // The session already escaped its engine text; the shell's texts may quote it or a typed path,
    // and escaping is idempotent, so every text on the bar goes through the same rule (CLI-13).
    if (!message.empty()) {
        view.error = escapeControls(message);
    } else if (session.lastError()) {
        view.error = *session.lastError();
    }
    view.notice = escapeControls(notice);
    view.hints  = keyHints(focus, commandLine);
    return view;
}

namespace {

// Letter form on the board; an engine line may name a cell off it (x,y then).
std::string cellText(Coord c, const Game& game) {
    const BoardSize size = game.size();
    const bool      on   = c.x >= 0 && c.y >= 0 && c.x < size.width && c.y < size.height;
    return on ? formatLetter(c, size.height) : formatXy(c);
}

std::string lineText(const std::vector<Coord>& line, const Game& game) {
    std::string out;
    for (Coord c : line) out += (out.empty() ? "" : " ") + cellText(c, game);
    return out;
}

std::string percent(const std::optional<double>& rate) {
    return rate ? std::format("{:.1f}%", *rate * 100.0) : "-";
}

// Cells read like the table's (`h8`); the rest in the library's default text form.
std::string valueText(const Value& value, const Game& game) {
    if (const auto* c = std::get_if<Coord>(&value)) return cellText(*c, game);
    if (const auto* line = std::get_if<std::vector<Coord>>(&value)) return lineText(*line, game);
    return gomo::format(value);
}

// Escaped once the whole row is built: the values are engine text (CLI-13).
CustomRow customRow(const CustomEvent& event, const Game& game) {
    std::string fields;
    for (const auto& [key, value] : event.fields) {
        fields += (fields.empty() ? "" : " ") + key + "=" + valueText(value, game);
    }
    return CustomRow{.tag = escapeControls(event.tag), .fields = escapeControls(fields)};
}

}  // namespace

std::string formatScore(const Score& score) {
    switch (score.kind) {
    case Score::Kind::Eval:
        return score.value > 0 ? std::format("+{}", score.value) : std::to_string(score.value);
    case Score::Kind::MateIn: return std::format("+M{}", score.value);
    case Score::Kind::MatedIn: return std::format("-M{}", score.value);
    case Score::Kind::MateUnknown: return "+M*";
    case Score::Kind::MatedUnknown: return "-M*";
    }
    return "?";
}

std::string formatCount(std::int64_t count) {
    if (count < 10'000 && count > -10'000) return std::to_string(count);
    const double value = static_cast<double>(count);
    const double size  = value < 0 ? -value : value;
    // Three significant digits, as Rapfi prints its own counts.
    const auto scaled = [](double v) {
        if (v < 0 ? -v < 10 : v < 10) return std::format("{:.2f}", v);
        if (v < 0 ? -v < 100 : v < 100) return std::format("{:.1f}", v);
        return std::format("{:.0f}", v);
    };
    if (size < 1e6) return scaled(value / 1e3) + "K";
    if (size < 1e9) return scaled(value / 1e6) + "M";
    return scaled(value / 1e9) + "G";
}

AnalysisView makeAnalysisView(const Session& session, std::optional<std::size_t> selected) {
    const AnalysisReport& report = session.analysis();
    const Game&           game   = session.game();
    AnalysisView          view;
    view.depth = report.depth() ? std::to_string(*report.depth()) : "-";
    view.nodes = report.nodes() ? formatCount(*report.nodes()) : "-";
    view.nps   = report.nps() ? formatCount(*report.nps()) : "-";
    view.time =
        report.elapsed()
            ? std::format("{:.2f}s", static_cast<double>(report.elapsed()->count()) / 1000.0)
            : "-";
    view.score    = report.score() ? formatScore(*report.score()) : "-";
    view.bestLine = lineText(report.bestLine(), game);
    for (const Candidate& row : report.candidates()) {
        view.rows.push_back(AnalysisRow{
            .rank     = row.rank ? std::to_string(*row.rank) : "-",
            .move     = row.move ? cellText(*row.move, game) : "-",
            .score    = row.score ? formatScore(*row.score) : "-",
            .visits   = row.visits ? formatCount(*row.visits) : "-",
            .winrate  = percent(row.winrate),
            .drawrate = percent(row.drawrate),
            .pv       = lineText(row.principalVariation, game),
            .line     = row.principalVariation,
        });
    }
    view.selected      = stepRow(selected, 0, view.rows.size());
    const bool current = session.analysisCurrent();
    if (current && view.selected) view.preview = view.rows[*view.selected].line;
    for (const CustomEvent& event : session.customReports()) {
        if (view.custom.size() == kMaxCustomRows) {
            ++view.customHidden;
        } else {
            view.custom.push_back(customRow(event, game));
        }
    }
    const StandardReports& standard = session.standardReports();
    for (const CellNote& note : standard.cells) {
        if (view.notes.size() == kMaxCustomRows) {
            ++view.notesHidden;
            continue;
        }
        std::string row = cellText(note.coord, game);
        if (!note.label.empty()) row += " " + note.label;
        if (note.value) row += (note.label.empty() ? " " : "=") + valueText(*note.value, game);
        view.notes.push_back(escapeControls(row));
    }
    std::string status;
    for (const StatusField& field : standard.status) {
        status += (status.empty() ? "" : "  ") + field.key + "=" + valueText(field.value, game);
    }
    view.engineStatus = escapeControls(status);
    if (const auto& progress = standard.progress) {
        std::string line = std::to_string(progress->done);
        if (progress->total) {
            line += "/" + std::to_string(*progress->total);
            if (*progress->total > 0) {
                line += std::format(" ({:.0f}%)", 100.0 * static_cast<double>(progress->done) /
                                                      static_cast<double>(*progress->total));
            }
        }
        if (!progress->text.empty()) line += " " + progress->text;
        view.progress = escapeControls(line);
    }
    switch (session.analysisEnd()) {
    case AnalysisEnd::NoValidMove: view.status = "no valid analyze move"; break;
    case AnalysisEnd::Unsupported: view.status = "analysis unsupported"; break;
    case AnalysisEnd::None:
        if (!current && !report.empty()) view.status = "report of another position";
        break;
    }
    return view;
}

}  // namespace gomo::cli
