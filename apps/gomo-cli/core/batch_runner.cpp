#include "core/batch_runner.hpp"

#include <format>
#include <string>
#include <variant>
#include <vector>

#include "core/command_parser.hpp"
#include "core/coord_notation.hpp"
#include "core/extension_file.hpp"
#include "core/view_models.hpp"

namespace gomo::cli {

namespace {

std::string escapeJson(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (unsigned char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20U) {
                out += std::format("\\u{:04x}", static_cast<unsigned>(c));
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r')) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return text;
}

bool isAsyncState(const SessionState::Variant& state) noexcept {
    return std::holds_alternative<SessionState::Searching>(state) ||
           std::holds_alternative<SessionState::Analyzing>(state) ||
           std::holds_alternative<SessionState::Busy>(state) ||
           std::holds_alternative<SessionState::Stopping>(state);
}

std::string formatCoord(Coord c, const Game& game) {
    const BoardSize sz = game.size();
    const bool      on = c.x >= 0 && c.y >= 0 && c.x < sz.width && c.y < sz.height;
    return on ? formatLetter(c, sz.height) : formatXy(c);
}

}  // namespace

void BatchSignal::notify() {
    {
        std::lock_guard lock(mutex_);
        ready_ = true;
    }
    cv_.notify_all();
}

void BatchSignal::wait(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    cv_.wait_for(lock, timeout, [this] { return ready_; });
    ready_ = false;
}

BatchResult runBatch(Session& session, std::string_view script, BatchOptions options,
                     std::function<void(std::string_view)> emit,
                     std::function<void()>                 waitForEvent) {
    const auto emitLine = [&emit](std::string_view line) {
        if (emit) emit(line);
    };
    const auto fail = [&](std::string msg) -> BatchResult {
        if (options.json) {
            emitLine(std::format("{{\"type\":\"error\",\"message\":\"{}\"}}", escapeJson(msg)));
        } else {
            emitLine("error: " + msg);
        }
        return BatchResult{.exitCode = 1, .errorMessage = std::move(msg)};
    };

    std::size_t pos     = 0;
    int         lineNum = 0;
    while (pos <= script.size()) {
        const std::size_t      nl  = script.find('\n', pos);
        const std::size_t      end = nl == std::string_view::npos ? script.size() : nl;
        const std::string_view raw = script.substr(pos, end - pos);
        pos                        = nl == std::string_view::npos ? script.size() + 1 : nl + 1;
        ++lineNum;

        const std::string_view line = trim(raw);
        if (line.empty() || line.starts_with('#')) continue;

        auto action = parseCommand(line, session.extensionNames());
        if (!action) { return fail(std::format("line {}: {}", lineNum, action.error().text)); }

        if (std::holds_alternative<Quit>(*action)) {
            if (options.json) {
                emitLine("{\"type\":\"ok\",\"command\":\"quit\"}");
            } else {
                emitLine("ok");
            }
            return BatchResult{.exitCode = 0};
        }
        if (const auto* help = std::get_if<Help>(&*action)) {
            std::string text{help->topic ? commandHelp(*help->topic)
                                         : std::string_view{"gomo-cli batch help"}};
            // An extension command's line carries its doc (EP-07 `doc` head).
            if (text.empty() && help->topic) {
                if (const auto* def = session.extension(*help->topic)) text = extensionHelp(*def);
            }
            if (options.json) {
                emitLine(std::format("{{\"type\":\"help\",\"text\":\"{}\"}}", escapeJson(text)));
            } else {
                emitLine(text.empty() ? "unknown command" : text);
            }
            continue;
        }
        if (std::holds_alternative<Save>(*action) || std::holds_alternative<Load>(*action)) {
            return fail(std::format("line {}: save/load not supported in batch mode", lineNum));
        }

        const bool isGo      = std::holds_alternative<Go>(*action);
        const bool isAnalyze = std::holds_alternative<Analyze>(*action);

        auto handled = session.handle(*action);
        if (!handled) { return fail(std::format("line {}: {}", lineNum, handled.error().text)); }

        // Wait deterministically for async commands (`go`, `analyze`, `cmd --until`) to finish.
        while (isAsyncState(session.state())) {
            (void)session.processEvents();
            if (!isAsyncState(session.state())) break;
            if (waitForEvent) waitForEvent();
        }
        // Drain any trailing items delivered with the terminal event.
        (void)session.processEvents();

        if (const auto* closed = std::get_if<SessionState::Closed>(&session.state())) {
            return fail(describe(*closed));
        }
        if (std::holds_alternative<SessionState::NoAnswer>(session.state())) {
            return fail(session.lastError().value_or("engine did not answer"));
        }

        if (isGo) {
            const auto best = session.bestMove();
            if (!best) { return fail(session.lastError().value_or("search produced no move")); }
            const std::string move = formatCoord(*best, session.game());
            const auto        view = makeAnalysisView(session, std::nullopt);
            if (options.json) {
                emitLine(std::format(
                    "{{\"type\":\"bestmove\",\"move\":\"{}\",\"depth\":\"{}\",\"score\":\"{}\"}}",
                    escapeJson(move), escapeJson(view.depth), escapeJson(view.score)));
            } else {
                emitLine("bestmove " + move);
            }
        } else if (isAnalyze) {
            if (session.analysisEnd() != AnalysisEnd::None) {
                return fail(session.lastError().value_or("analysis ended without result"));
            }
            const auto view = makeAnalysisView(session, std::nullopt);
            if (options.json) {
                std::string arr = "[";
                for (std::size_t i = 0; i < view.rows.size(); ++i) {
                    if (i > 0) arr += ",";
                    arr += std::format(
                        "{{\"rank\":\"{}\",\"move\":\"{}\",\"score\":\"{}\",\"pv\":\"{}\"}}",
                        escapeJson(view.rows[i].rank), escapeJson(view.rows[i].move),
                        escapeJson(view.rows[i].score), escapeJson(view.rows[i].pv));
                }
                arr += "]";
                emitLine(std::format("{{\"type\":\"analysis\",\"candidates\":{}}}", arr));
            } else {
                for (const auto& row : view.rows) {
                    emitLine(std::format("analysis {} {} {}", row.rank, row.move, row.score));
                }
            }
        } else {
            if (options.json) {
                emitLine(std::format("{{\"type\":\"ok\",\"command\":\"{}\"}}", escapeJson(line)));
            } else {
                emitLine("ok");
            }
        }
    }
    return BatchResult{.exitCode = 0};
}

}  // namespace gomo::cli
