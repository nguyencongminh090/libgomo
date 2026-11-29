#include "tui/panels.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/coord_notation.hpp"

namespace gomo::cli::tui {

using namespace ftxui;

namespace {

// Two digits fit a three-column cell; a longer line is cut there.
constexpr std::size_t kMaxPvNumbers = 99;

// A label centred in a three-column cell: ` a `, `aa `, ` 9 `, `12 `.
std::string cellLabel(const std::string& label) {
    return label.size() == 1 ? " " + label + " " : label + " ";
}

std::optional<std::size_t> pvIndex(const BoardView& view, Coord c) {
    const std::size_t shown = std::min(view.pv.size(), kMaxPvNumbers);
    for (std::size_t i = 0; i < shown; ++i) {
        if (view.pv[i] == c) return i;
    }
    return std::nullopt;
}

bool isPortal(const BoardView& view, Coord c) {
    return std::ranges::any_of(
        view.portals, [c](const auto& link) { return link.first == c || link.second == c; });
}

bool isHoshi(int width, int height, Coord c) noexcept {
    if (width == 15 && height == 15) {
        return (c.x == 7 && c.y == 7) || ((c.x == 3 || c.x == 11) && (c.y == 3 || c.y == 11));
    }
    if (width == 19 && height == 19) {
        const bool hx = c.x == 3 || c.x == 9 || c.x == 15;
        const bool hy = c.y == 3 || c.y == 9 || c.y == 15;
        return hx && hy;
    }
    return false;
}

Element styleScore(Element elem, std::string_view score) {
    if (score.starts_with("+M")) return std::move(elem) | color(Color::Green) | bold;
    if (score.starts_with("-M")) return std::move(elem) | color(Color::Red) | bold;
    if (score.starts_with('+')) return std::move(elem) | color(Color::Green);
    if (score.starts_with('-') && score.size() > 1) return std::move(elem) | color(Color::Red);
    return elem;
}

Element cell(const BoardView& view, Coord c, BoardTheme theme) {
    const CellView content = view.at(c);
    const bool     last    = view.lastMove == c;
    const bool     unicode = theme == BoardTheme::Unicode;
    Element        out;
    if (content == CellView::Black || content == CellView::White) {
        const std::string stone =
            content == CellView::Black ? (unicode ? "●" : "X") : (unicode ? "○" : "O");
        out = text(last ? "[" + stone + "]" : " " + stone + " ");
        if (content == CellView::Black) {
            out = out | bold;
            if (unicode && !last) out = out | color(Color::Cyan);
        } else if (unicode && !last) {
            out = out | color(Color::White);
        }
        if (last) out = out | color(Color::Yellow);
    } else if (content == CellView::Blocked) {
        out = text(" # ") | dim;
    } else if (view.bestMove == c) {
        out = text(" * ") | bold | color(Color::Green);
    } else if (auto index = pvIndex(view, c)) {
        out = text(std::format("{:>2} ", *index + 1)) | color(Color::Cyan);
    } else if (auto note = std::ranges::find(view.notes, c, &std::pair<Coord, char>::first);
               note != view.notes.end()) {
        out = text(std::format(" {} ", note->second)) | bold | color(Color::Yellow);
    } else if (isPortal(view, c)) {
        out = text(" @ ") | color(Color::Magenta);
    } else if (unicode && isHoshi(view.width, view.height, c)) {
        out = text(" + ") | color(Color::GrayLight);
    } else {
        out = text(unicode ? " · " : " . ") | dim;
    }
    if (view.cursor == c) out = out | inverted;
    return out;
}

std::string sideName(Side side, BoardTheme theme) {
    if (theme == BoardTheme::Unicode) return side == Side::Black ? "black (●)" : "white (○)";
    return side == Side::Black ? "black (X)" : "white (O)";
}

}  // namespace

Element panelFrame(const std::string& title, Element content, bool focused) {
    Element head = text(" " + title + " ");
    if (focused) head = head | bold;
    return window(std::move(head), std::move(content),
                  focused ? BorderStyle::DOUBLE : BorderStyle::ROUNDED);
}

Element renderBoard(const BoardView& view, BoardTheme theme) {
    const std::size_t labelWidth = std::to_string(std::max(view.height, 1)).size();
    const std::string margin(labelWidth + 1, ' ');

    Elements columns{text(margin)};
    for (const auto& label : view.columnLabels) columns.push_back(text(cellLabel(label)));
    Elements rows{hbox(std::move(columns)) | dim};

    for (int y = 0; y < view.height; ++y) {
        const std::string& label = view.rowLabels[static_cast<std::size_t>(y)];
        Elements line{text(std::string(labelWidth - label.size(), ' ') + label + " ") | dim};
        for (int x = 0; x < view.width; ++x) line.push_back(cell(view, Coord{x, y}, theme));
        rows.push_back(hbox(std::move(line)));
    }
    if (view.torus) rows.push_back(text(margin + "~ torus: edges wrap ~") | dim);
    if (!view.portals.empty()) {
        std::string links = margin + "portals:";
        for (const auto& [a, b] : view.portals) {
            links += " " + formatLetter(a, view.height) + "-" + formatLetter(b, view.height);
        }
        rows.push_back(text(links) | dim);
    }
    return vbox(std::move(rows));
}

Element renderBoardPanel(const BoardView& view, bool focused, BoardTheme theme) {
    const std::string title = std::format("Board {}x{}, {} to move", view.width, view.height,
                                          sideName(view.sideToMove, theme));
    return panelFrame(title, renderBoard(view, theme), focused);
}

Element renderMoveList(const MoveListView& view, int selected, bool focused) {
    Elements   rows;
    const auto row = [&](int ply, std::string body, bool undone) {
        const bool chosen = ply == selected;
        Element    line   = text(std::format("{}{:>3} {}", chosen ? ">" : " ", ply, body));
        if (undone) line = line | dim;
        if (ply == view.cursor) line = line | bold;
        if (chosen) {
            line = line | focus;
            if (focused) line = line | inverted;
        }
        rows.push_back(std::move(line));
    };
    row(0, "start", false);
    for (const MoveEntry& move : view.moves) {
        const std::string side = move.side == Side::Black ? "X" : "O";
        row(move.ply, std::format("{} {:<4}{}", side, move.label, move.undone ? " undone" : ""),
            move.undone);
    }
    return vbox(std::move(rows)) | vscroll_indicator | yframe;
}

Element renderMoveListPanel(const MoveListView& view, int selected, bool focused) {
    return panelFrame("Moves", renderMoveList(view, selected, focused), focused);
}

Color consoleColor(ConsoleKind kind) {
    switch (kind) {
    case ConsoleKind::Sent: return Color::Blue;
    case ConsoleKind::Info: return Color::Cyan;
    case ConsoleKind::BestMove: return Color::Green;
    case ConsoleKind::Message: return Color::White;
    case ConsoleKind::Error: return Color::Red;
    case ConsoleKind::Unparsed: return Color::GrayDark;
    case ConsoleKind::Custom: return Color::Magenta;
    case ConsoleKind::Closed: return Color::Yellow;
    }
    return Color::Default;
}

Element renderConsole(const ConsoleView& view) {
    Elements filters;
    for (std::size_t i = 0; i < kConsoleKinds; ++i) {
        const auto kind  = static_cast<ConsoleKind>(i);
        Element    label = text(std::format("{}:{}", i + 1, consoleKindLabel(kind)));
        label = view.shown[i] ? label | color(consoleColor(kind)) : label | dim | strikethrough;
        if (i > 0) filters.push_back(text(" "));
        filters.push_back(std::move(label));
    }
    Elements rows;
    for (const ConsoleRow& row : view.rows) {
        rows.push_back(text(row.text) | color(consoleColor(row.kind)));
    }
    if (!rows.empty()) rows.back() = rows.back() | focus;  // keeps the newest shown row in view
    return vbox({hbox(std::move(filters)) | xframe,
                 vbox(std::move(rows)) | vscroll_indicator | yframe | flex});
}

Element renderConsolePanel(const ConsoleView& view, bool focused) {
    std::string title = "Console";
    if (view.paused) title += std::format(", paused, {} new", view.newRows);
    if (view.below > 0) title += std::format(", {} below", view.below);
    return panelFrame(title, renderConsole(view), focused);
}

Element renderAnalysis(const AnalysisView& view, bool focused, bool autoHideEmpty) {
    Element  summary = hbox({text(std::format("depth {}  nodes {}  nps {}  time {}  score ",
                                              view.depth, view.nodes, view.nps, view.time)),
                             styleScore(text(view.score), view.score)});
    Elements rows{std::move(summary),
                  text("best  " + (view.bestLine.empty() ? std::string{"-"} : view.bestLine))};
    if (!view.status.empty()) rows.push_back(text(view.status) | color(Color::Yellow) | bold);

    const bool filterCols = autoHideEmpty && !view.rows.empty();
    const bool showVisits = !filterCols || std::ranges::any_of(view.rows, [](const auto& r) {
        return r.visits != "-";
    });
    const bool showWin    = !filterCols || std::ranges::any_of(view.rows, [](const auto& r) {
        return r.winrate != "-";
    });
    const bool showDraw   = !filterCols || std::ranges::any_of(view.rows, [](const auto& r) {
        return r.drawrate != "-";
    });

    std::string header = std::format(" {:>2} {:<4} {:>6}", "#", "move", "score");
    if (showVisits) header += std::format(" {:>6}", "visits");
    if (showWin) header += std::format(" {:>6}", "win");
    if (showDraw) header += std::format(" {:>6}", "draw");
    header += " pv";
    rows.push_back(text(header) | dim);

    Elements table;
    for (std::size_t i = 0; i < view.rows.size(); ++i) {
        const AnalysisRow& row    = view.rows[i];
        const bool         chosen = view.selected == i;
        std::string        tail;
        if (showVisits) tail += std::format(" {:>6}", row.visits);
        if (showWin) tail += std::format(" {:>6}", row.winrate);
        if (showDraw) tail += std::format(" {:>6}", row.drawrate);
        tail += " " + row.pv;

        Element prefix =
            text(std::format("{}{:>2} {:<4} ", chosen ? ">" : " ", row.rank, row.move)) | notflex;
        Element scoreEl = styleScore(text(std::format("{:>6}", row.score)), row.score) | notflex;
        Element line    = hbox({std::move(prefix), std::move(scoreEl), text(tail) | flex_shrink});
        if (chosen) {
            line = line | focus;
            if (focused) line = line | inverted;
        }
        table.push_back(std::move(line));
    }
    rows.push_back(vbox(std::move(table)) | vscroll_indicator | yframe | flex);
    // Outside the table's frame, so a long table shrinks and the custom area stays in view. Only
    // drawn when there is something to show (F8).
    if (!view.custom.empty()) {
        rows.push_back(text("custom") | dim);
        for (const CustomRow& row : view.custom) {
            rows.push_back(text(row.tag + "  " + row.fields) |
                           color(consoleColor(ConsoleKind::Custom)));
        }
        if (view.customHidden > 0) {
            rows.push_back(text(std::format("+{} more", view.customHidden)) | dim);
        }
    }
    // Standard tags (EP-10): engine status, progress and cell notes, each only when sent.
    if (!view.engineStatus.empty()) rows.push_back(text("status  " + view.engineStatus));
    if (!view.progress.empty()) rows.push_back(text("progress  " + view.progress));
    if (!view.notes.empty()) {
        rows.push_back(text("cells") | dim);
        for (const std::string& note : view.notes) {
            rows.push_back(text(note) | color(Color::Yellow));
        }
        if (view.notesHidden > 0) {
            rows.push_back(text(std::format("+{} more", view.notesHidden)) | dim);
        }
    }
    // No xframe: it would scroll sideways to a selected row wider than the panel. Long lines
    // are cut at the frame like the console's.
    return vbox(std::move(rows));
}

Element renderAnalysisPanel(const AnalysisView& view, bool focused, bool autoHideEmpty) {
    return panelFrame("Analysis", renderAnalysis(view, focused, autoHideEmpty), focused);
}

Element renderCommandLine(const std::string& line, const std::optional<ParseError>& error,
                          const std::vector<std::string>& candidates, std::size_t cursor) {
    Element input;
    if (cursor >= line.size()) {
        input = hbox({text(":" + line), text(" ") | inverted});
    } else {
        std::size_t next = cursor + 1;
        while (next < line.size() && (static_cast<unsigned char>(line[next]) & 0xC0U) == 0x80U) {
            ++next;
        }
        input =
            hbox({text(":" + line.substr(0, cursor)),
                  text(line.substr(cursor, next - cursor)) | inverted, text(line.substr(next))});
    }
    if (error) {
        // The column is 1-based in the typed text; the `:` takes display column 0.
        const auto  column = static_cast<std::size_t>(std::max(error->column, 1));
        std::string note   = std::string(column, ' ') + "^ " + error->text;
        if (error->column > 0) note += std::format(" (column {})", error->column);
        return vbox({std::move(input), text(note) | color(Color::Red)});
    }
    if (!candidates.empty()) {
        std::string list;
        for (const auto& name : candidates) list += (list.empty() ? " " : "  ") + name;
        return vbox({std::move(input), text(list) | dim});
    }
    return input;
}

Element renderStatusBar(const StatusView& view, bool includeHints) {
    Elements parts{text(view.engine + ": ")};
    Element  state = text(view.state);
    if (view.down) {
        state = std::move(state) | color(Color::Red) | bold;
    } else if (view.state == "idle") {
        state = std::move(state) | color(Color::Green);
    } else if (view.state == "searching" || view.state == "analyzing") {
        state = std::move(state) | color(Color::Cyan) | bold;
    } else if (view.state == "busy" || view.state == "stopping" || view.state == "restarting") {
        state = std::move(state) | color(Color::Yellow);
    }
    parts.push_back(std::move(state));
    parts.push_back(text(" | " + view.rules + " | " + view.side));
    if (!view.error.empty())
        parts.push_back(hbox({text(" | "), text(view.error) | color(Color::Red)}));
    if (!view.notice.empty()) parts.push_back(text(" | " + view.notice));
    if (includeHints) parts.push_back(text(" | " + view.hints) | dim);
    // xframe: a narrow terminal cuts the end instead of squeezing every part.
    return hbox(std::move(parts)) | xframe;
}

Element renderFooter(const StatusView& view) { return text(view.hints) | dim | xframe; }

Element renderHelpOverlay(std::span<const std::string> extensions, std::string_view topic,
                          std::string_view extensionDetail) {
    Elements rows;
    rows.push_back(text("Keybindings") | bold | color(Color::Cyan));
    rows.push_back(
        text("  Global:   : command  Tab/S-Tab focus  a analysis  m/c panels  ? help  q quit"));
    rows.push_back(text("            u undo  r redo  g go  s stop"));
    rows.push_back(
        text("  Board:    arrows/hjkl move  Enter play  p play best  click select/play"));
    rows.push_back(text("  Moves:    Up/Down/j/k select  Home/End bounds  Enter jump"));
    rows.push_back(text("  Console:  1-8 filter  Space pause  Up/Down/PgUp/PgDn scroll"));
    rows.push_back(text("  Analysis: Up/Down/j/k preview  Enter play candidate"));
    rows.push_back(separator());
    rows.push_back(text("Commands") | bold | color(Color::Cyan));
    rows.push_back(
        text("  play <coord|best>   undo / redo / new [W H]   go [time=ms] [depth=n] [nodes=n]"));
    rows.push_back(
        text("  analyze <coord>...  stop   raw <line>   cmd <line> [--force] [--until <tok>]"));
    rows.push_back(
        text("  rule <freestyle|standard|renju> [opening free|swap1|swap2] [maxmoves N]"));
    rows.push_back(
        text("  layout block|portal|torus|clear   ext rule|layout <k> <v>   engine restart"));
    rows.push_back(text("  save <file>   load <file>   help [cmd]   quit"));
    if (!extensions.empty()) {
        std::string extLine = "  Extensions:";
        for (const std::string& name : extensions) extLine += " " + name;
        rows.push_back(text(extLine) | color(Color::Magenta));
    }
    if (!topic.empty()) {
        rows.push_back(separator());
        const std::string_view detail = commandHelp(topic);
        if (!detail.empty() || !extensionDetail.empty()) {
            const std::string_view shown = detail.empty() ? extensionDetail : detail;
            rows.push_back(text("Topic: " + std::string(shown)) | color(Color::Yellow) | bold);
        } else {
            rows.push_back(text("Topic: " + std::string(topic)) | color(Color::Yellow) | bold);
        }
    }
    rows.push_back(separator());
    rows.push_back(text("Press Esc, ?, or q to close") | dim | center);
    return window(text(" Help ") | bold, vbox(std::move(rows)), BorderStyle::DOUBLE) | clear_under;
}

}  // namespace gomo::cli::tui
