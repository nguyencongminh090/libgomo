// The request state machine (app core layer, planning gomo-cli "Request state machine"): turns
// Actions into EnginePort / CommandPort calls and queue items into state, on the UI thread only.
//
// Thread rule (the boundary, see event_queue.hpp rules 1-8 and protocol.hpp): every member of
// Session is read and changed on the UI thread. Engine threads reach it only through the
// EventQueue, which processEvents() drains. Session calls the ports from the UI thread; a port
// call may block briefly on the adapter's write lock, never on an engine reply. restart() blocks
// until the old engine process is reaped (up to about 2 x the process grace).
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/analysis.hpp"
#include "core/command_parser.hpp"
#include "core/event_queue.hpp"
#include "core/game.hpp"
#include "core/protocol.hpp"
#include "core/standard_tags.hpp"
#include "gomo/core/coord.hpp"
#include "gomo/core/engine_port.hpp"
#include "gomo/core/search_event.hpp"
#include "gomo/profile/profile.hpp"

namespace gomo::cli {

/// The most characters engineName() holds (escapeControls(): code points, an escape counting as
/// four, a cut name ending with `…`). Counts characters, not terminal columns: a wide CJK name
/// may take up to twice as many columns.
inline constexpr std::size_t kEngineNameMaxChars = 64;

/// Why the session refused an action. Nothing was sent when one is returned, unless the text
/// says the engine refused a line it was sent.
struct SessionError {
    std::string text{};  ///< One line for the user.

    /// Compares the text.
    bool operator==(const SessionError&) const = default;
};

/// The engine states of the session (planning "Request state machine"). Nested, because
/// gomo::cli::Closed is the queue item.
struct SessionState {
    /// No request runs; `go`, `analyze` and `cmd` are accepted.
    struct Idle {
        /// Always equal.
        bool operator==(const Idle&) const = default;
    };
    /// A `go` search runs.
    struct Searching {
        std::uint64_t id{};  ///< Request id of the search.
        /// Compares the id.
        bool operator==(const Searching&) const = default;
    };
    /// An `analyze` command (Until) runs.
    struct Analyzing {
        std::uint64_t id{};  ///< Request id of the analysis.
        /// Compares the id.
        bool operator==(const Analyzing&) const = default;
    };
    /// A `cmd ... --until` command runs.
    struct Busy {
        std::uint64_t id{};  ///< Request id of the command.
        /// Compares the id.
        bool operator==(const Busy&) const = default;
    };
    /// `stop` or a force was sent; waiting for the end of request `id`.
    struct Stopping {
        std::uint64_t id{};  ///< Request id being stopped.
        /// Compares the id.
        bool operator==(const Stopping&) const = default;
    };
    /// A search timed out and the engine never answered; the library stays Busy (AUD-03).
    struct NoAnswer {
        /// Always equal.
        bool operator==(const NoAnswer&) const = default;
    };
    /// The engine is gone. Only `engine restart` and local board commands work.
    struct Closed {
        std::optional<CloseReason> reason{};      ///< Empty when the engine never started.
        std::optional<int>         exitStatus{};  ///< Exit code, -N for signal N; empty if unknown.
        /// Compares reason and exit status.
        bool operator==(const Closed&) const = default;
    };
    /// One of the states above.
    using Variant = std::variant<Idle, Searching, Analyzing, Busy, Stopping, NoAnswer, Closed>;
};

/// What handle() did with an action.
enum class Handled {
    Done,  ///< The session carried it out.
    Shell  ///< `save`, `load`, `quit`: file and app actions the TUI shell carries out.
};

/// Returns a short user message for `error` (e.g. "engine is busy").
[[nodiscard]] std::string_view describe(EngineError error) noexcept;

/// Returns the user text of a closed engine with its reason and exit status or signal, e.g.
/// "engine closed (end of output), exit status 3: engine restart".
[[nodiscard]] std::string describe(const SessionState::Closed& closed);

/// Owns the game and the engine stack, runs one request at a time and follows each to its end.
/// Not thread-safe: UI thread only (see the rule at the top of this file).
class Session {
  public:
    /// Takes the game (its limits() are the `go` defaults, e.g. `--time`) and the factory that
    /// builds each engine stack. `queue` must outlive this. Nothing starts until start().
    Session(Game game, EventQueue& queue, EngineFactory factory);
    /// Destroys the engine stack (closing its transport first).
    ~Session();
    Session(const Session&)            = delete;
    Session& operator=(const Session&) = delete;

    /// Builds the first engine stack in a new generation. On error the state is Closed with no
    /// reason and lastError() holds the text.
    [[nodiscard]] std::expected<void, SessionError> start();

    /// Asks the engine for its name with the protocol's identification command (ABOUT), as a
    /// Busy request so it never overlaps a search: call it right after start() or restart(); a
    /// `go` before the reply is refused as busy. The reply sets engineName(). Errors: the engine is
    /// closed or a request runs (nothing sent), or the library refused the write.
    [[nodiscard]] std::expected<void, SessionError> identify();

    /// Carries out one action. Board actions change the game (also while the engine runs).
    /// `go` and `analyze` need Idle or NoAnswer (`analyze` over a search forces: YXSTOP, then the
    /// analysis after the move). `analyze` sends exactly its cells; one off the board refuses it
    /// with nothing sent, while occupied or blocked cells go to the engine, which rejects them.
    /// `stop` ends a search with YXSTOP and an Until with its cancel flag plus the nudge line.
    /// `cmd` without `--until` needs no reply; with `--force` it is queued over the running work.
    /// An ExtCall runs an installed extension command the same way (args typed by commandArgs,
    /// lines built by ProtocolCommands::extension, `until=` through profile::completion).
    /// Errors: Busy and Unsupported from the library (shown, never retried), a closed engine, `play
    /// best` without a best move for this position, the game's own errors.
    [[nodiscard]] std::expected<Handled, SessionError> handle(const Action& action);

    /// Drains the queue, moves the state for every engine event and close of this generation,
    /// and returns the items in push order for the console. Call it on each wake and each frame.
    std::vector<QueueItem> processEvents();

    /// Closes and destroys the engine stack (blocking until its process is reaped), starts a new
    /// generation and builds a new stack. Items of the old stack are dropped from then on.
    /// engineName() is cleared; a successful restart also clears lastError(). Clears a
    /// requestRestart() mark, also when it fails.
    [[nodiscard]] std::expected<void, SessionError> restart();

    /// Marks a restart as due without blocking, so a frame can show "restarting" before the shell
    /// calls restart() (CLI-16). Until then engine actions and identify() are refused ("engine is
    /// restarting", nothing sent); board actions work and queue items are applied as before.
    void requestRestart() noexcept { restartRequested_ = true; }
    /// Drops a requestRestart() mark without restarting (quit before the restart ran).
    void cancelRestart() noexcept { restartRequested_ = false; }
    /// True between requestRestart() and the next restart() or cancelRestart().
    [[nodiscard]] bool restartRequested() const noexcept { return restartRequested_; }

    /// Installs the extension-file commands (loadExtensionFile); handle(ExtCall) runs them. Keeps
    /// them across restarts. Call before the first ExtCall; UI thread.
    void setExtensions(std::vector<profile::CommandDef> commands);
    /// The CLI names of the installed extension commands, in definition order.
    [[nodiscard]] const std::vector<std::string>& extensionNames() const noexcept {
        return extensionNames_;
    }
    /// The installed extension command called `name`, or nullptr (for `help <name>`).
    [[nodiscard]] const profile::CommandDef* extension(std::string_view name) const;

    /// The engine's name and the first word of its version from its identification reply; empty
    /// until it answered, and again after a restart. Control characters are escaped
    /// (escapeControls()) and the text is cut at kEngineNameMaxChars.
    [[nodiscard]] const std::string& engineName() const noexcept { return engineName_; }
    /// The current engine state.
    [[nodiscard]] const SessionState::Variant& state() const noexcept { return state_; }
    /// Id of a command forced over the running work, until that work ends.
    [[nodiscard]] std::optional<std::uint64_t> pendingId() const noexcept;
    /// The game being analysed.
    [[nodiscard]] const Game& game() const noexcept { return game_; }
    /// Replaces the game with a loaded script (Game::load); the shown best move is kept only if it
    /// still fits the position.
    [[nodiscard]] std::expected<void, LoadError> loadScript(std::string_view script);

    /// Moves the game's cursor to `ply` (Game::jumpTo; the move list's Enter). The whole record
    /// is kept, so it works while the engine runs. Error: `ply` outside 0..record().size().
    [[nodiscard]] std::expected<void, SessionError> jumpTo(int ply);

    /// The last search's best move, if it was searched on the current position.
    [[nodiscard]] std::optional<Coord> bestMove() const;
    /// The best line of the current or last request's reports (AnalysisReport::bestLine(): a
    /// line of only lower-ranked PVs does not replace it), if that request was sent for the current
    /// position; empty otherwise, so a stale line is never drawn. Kept after a report without a PV
    /// (Rapfi's closing summary line).
    [[nodiscard]] std::vector<Coord> shownPv() const;
    /// The last progress report of the current or last request.
    [[nodiscard]] const std::optional<InfoEvent>& lastInfo() const noexcept { return info_; }
    /// The merged progress reports (F2 summary and multi-PV table) of the current or last
    /// request; cleared when a request starts. Check analysisCurrent() before drawing its lines.
    [[nodiscard]] const AnalysisReport& analysis() const noexcept { return analysis_; }
    /// True when the current or last request was sent for the current position, so the report's
    /// lines may be drawn on the board.
    [[nodiscard]] bool analysisCurrent() const;
    /// Why the last analysis ended without a search result (NoValidMove or Unsupported); None
    /// otherwise, and again when a new request starts.
    [[nodiscard]] AnalysisEnd analysisEnd() const noexcept { return analysisEnd_; }
    /// The latest parse-rule CustomEvent per tag of the current or last request, in the order
    /// the tags were first seen (F8 custom area); cleared with analysis(). The `about` tag
    /// (identify, stop nudge) is never kept. Fields are raw engine text: escape before showing.
    [[nodiscard]] const std::vector<CustomEvent>& customReports() const noexcept {
        return customs_;
    }
    /// The standard-tag reports (`gomo.cell`, `gomo.status`, `gomo.progress`) of the current or
    /// last request; cleared with analysis(). Their events are not in customReports(). Raw engine
    /// text: escape before showing; check analysisCurrent() before drawing the cell notes.
    [[nodiscard]] const StandardReports& standardReports() const noexcept { return standard_; }
    /// The last search's terminal event (best move, swap, pass, resign or error).
    [[nodiscard]] const std::optional<SearchEvent>& lastResult() const noexcept { return result_; }
    /// The last error: an engine ERROR reply, an ErrorEvent, a refused call or a failed start.
    /// Engine text in it has its control characters escaped (escapeControls()).
    [[nodiscard]] const std::optional<std::string>& lastError() const noexcept { return error_; }
    /// The generation of the current engine stack.
    [[nodiscard]] Generation generation() const { return queue_.generation(); }

  private:
    // What a forced command becomes once the work it waits for has ended.
    struct Pending {
        std::uint64_t         id{};
        SessionState::Variant next{};
        RequestSink*          sink{nullptr};  // its sink when it is an Until, for cancel
        // The position an Until (analysis, `cmd --until`) was sent for: it resets the reports
        // when it starts, as unforced. Empty for a plain command, which keeps them (CLI-17).
        std::optional<Position> position{};
    };

    std::expected<Handled, SessionError> boardAction(const Action& action);
    std::expected<Handled, SessionError> go(const Go& go);
    std::expected<Handled, SessionError> analyze(const Analyze& analyze);
    // Clears the reports of the previous request (info_, analysis_, analysisEnd_, customs_,
    // standard_).
    void                                 resetReports();
    std::expected<Handled, SessionError> command(const Cmd& cmd);
    std::expected<Handled, SessionError> extension(const ExtCall& call);
    // Sends `command` as a new request: a None command when `done` is empty, else an Until that
    // ends on `done` (Busy). With `force` it is queued over the running work.
    std::expected<Handled, SessionError> run(Command command, RequestSink::Predicate done,
                                             bool force);
    std::expected<Handled, SessionError> stop();
    std::expected<Handled, SessionError> raw(const Raw& raw);
    std::expected<void, SessionError>    engineReady() const;
    std::expected<void, SessionError>    refuse(EngineError error);
    std::expected<void, SessionError>    refuse(std::string text);
    void                                 onEngineEvent(const EngineEvent& item);
    void                                 endRequest(const SearchEvent& event, bool search);
    // Running request id, or 0 when none (Idle, NoAnswer, Closed).
    [[nodiscard]] std::uint64_t activeId() const noexcept;
    // Sets the cancel flag of the running Until (if any) and sends YXSTOP plus the nudge.
    void cancelUntil(std::uint64_t id);

    Game                        game_;
    EventQueue&                 queue_;
    EngineFactory               factory_;
    std::unique_ptr<EngineLink> link_;
    SessionState::Variant       state_{SessionState::Closed{}};
    std::optional<Pending>      pending_;
    std::uint64_t               nextId_{0};
    RequestSink*                untilSink_{nullptr};  // the running Until's sink, in link_
    std::uint64_t               searchId_{0};         // id of the last `go` search
    std::optional<Position>     searched_;            // position of the running/last search
    std::optional<Position>     requested_;  // position of the last go/analyze/Until request
    std::optional<Coord>        best_;
    std::optional<InfoEvent>    info_;
    AnalysisReport              analysis_;
    AnalysisEnd                 analysisEnd_{AnalysisEnd::None};
    // One entry per tag, replaced in place; bounded by the parse rules' names (tag = rule name).
    std::vector<CustomEvent>         customs_;
    StandardReports                  standard_;
    std::optional<SearchEvent>       result_;
    std::optional<std::string>       error_;
    std::string                      engineName_;
    std::vector<profile::CommandDef> extensions_;
    std::vector<std::string>         extensionNames_;
    bool                             restartRequested_{false};
};

}  // namespace gomo::cli
