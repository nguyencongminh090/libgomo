// The gomo-cli shell (TUI layer): panel layout, keyboard focus and key -> Action mapping over one
// Session. UI thread only; it holds UI state (focus, board cursor, move list selection, console
// history, command line) and renders view-models built from the session on every frame.
//
// Extending: add the panel to core Panel (and kShellPanelOrder, or a focus key like `a` for the
// CLI-08 analysis panel), render it in render(), and route its keys in onEvent(). Every game or
// engine change goes through dispatch() (an Action) or a Session method, never through FTXUI state.
// File I/O of `save` and `load` lives here, so the core stays free of it.
#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "core/command_parser.hpp"
#include "core/console.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"
#include "tui/panels.hpp"

namespace gomo::cli::tui {

/// File I/O hooks for Shell's `save` and `load` actions. Empty callbacks default to
/// std::ifstream/std::ofstream; tests inject in-memory callbacks to avoid filesystem I/O.
struct FileIo {
    /// Reads the whole file at `path`; returns std::nullopt when unreadable.
    std::function<std::optional<std::string>(const std::string& path)> read;
    /// Writes `content` to `path` (truncating); returns false on write error.
    std::function<bool(const std::string& path, std::string_view content)> write;
};

/// Keyboard focus, board cursor, move list selection, console and command line over one Session.
class Shell {
  public:
    /// `session` must outlive the shell; `quit` ends the app loop (q, Ctrl-C, a Quit action).
    /// `wake` posts an event to the app loop (UI thread). With it `engine restart` is deferred:
    /// the next render() shows "restarting" and calls `wake` once, and the next onEvent() then
    /// runs the blocking restart (CLI-16). Without it the restart runs inside dispatch(). `fileIo`
    /// overrides filesystem access for `save` and `load` when non-empty.
    Shell(Session& session, std::function<void()> quit, std::function<void()> wake = {},
          FileIo fileIo = {});

    /// Drains the session's event queue (Session::processEvents) into the console. Call on every
    /// event and frame.
    void drain();
    /// Handles one key or wake event; true when it was used. Drains first, then runs a deferred
    /// restart whose "restarting" frame was rendered (blocking up to about 1 s), before the event
    /// itself. While the command line is active it takes every key but Ctrl-C, so typing `quit`
    /// does not quit on the `q`.
    bool onEvent(const ftxui::Event& event);
    /// Builds the whole screen from fresh view-models. When `terminalWidth > 0` and narrower than
    /// the three-column threshold, falls back to a stacked vertical layout. The first render of a
    /// deferred restart calls the `wake` hook, so the restart runs only after this frame is on
    /// the terminal.
    [[nodiscard]] ftxui::Element render(int terminalWidth = 0);

    /// Carries out `action` through the session; a refusal is shown on the status line. `save`,
    /// `load` and `quit` are done here; after `engine restart` the engine is asked for its name.
    /// With a `wake` hook `engine restart` only marks the restart (a second one is merged into
    /// it) and a quit cancels a marked one.
    void dispatch(const Action& action);

    /// Shows `text` on the status line as an error until the next action (e.g. extension-file
    /// load errors at startup).
    void showError(std::string text) { message_ = std::move(text); }

    /// Sets the board rendering theme (Ascii or Unicode).
    void setBoardTheme(BoardTheme theme) noexcept { boardTheme_ = theme; }
    /// Returns the active board rendering theme.
    [[nodiscard]] BoardTheme boardTheme() const noexcept { return boardTheme_; }

    /// When true, renders key hints on a dedicated footer line below the status bar.
    void setSplitFooter(bool split) noexcept { splitFooter_ = split; }
    /// True when the dedicated key-hints footer is enabled.
    [[nodiscard]] bool splitFooter() const noexcept { return splitFooter_; }

    /// True when the MoveList panel is visible.
    [[nodiscard]] bool showMoveList() const noexcept { return showMoves_; }
    /// True when the Console panel is visible.
    [[nodiscard]] bool showConsole() const noexcept { return showConsole_; }
    /// True when the in-app help overlay is open.
    [[nodiscard]] bool helpOpen() const noexcept { return helpOpen_; }
    /// Toggles MoveList visibility; moves focus to the next visible panel if it held focus.
    void toggleMoveList();
    /// Toggles Console visibility; moves focus to the next visible panel if it held focus.
    void toggleConsole();

    /// The panel holding the keyboard focus (the one Esc returns to from the command line).
    [[nodiscard]] Panel focus() const noexcept { return focus_; }
    /// True while the command line takes the keys (after `:`).
    [[nodiscard]] bool commandActive() const noexcept { return commandActive_; }
    /// The board cursor.
    [[nodiscard]] const BoardCursor& cursor() const noexcept { return cursor_; }
    /// The selected move list row (a ply, 0 is the empty board).
    [[nodiscard]] int selected() const noexcept { return selected_; }
    /// The last refusal or error shown on the status line; empty when the last action worked.
    [[nodiscard]] const std::string& message() const noexcept { return message_; }
    /// The last success notice (`saved <file>`, `loaded <file>`); empty when none.
    [[nodiscard]] const std::string& notice() const noexcept { return notice_; }
    /// The selected analysis table row; empty when none. Clamped onto the table when drawn.
    [[nodiscard]] std::optional<std::size_t> analysisRow() const noexcept { return analysisRow_; }
    /// The console history.
    [[nodiscard]] const ConsoleLog& console() const noexcept { return console_; }
    /// The command line.
    [[nodiscard]] const CommandLine& commandLine() const noexcept { return commandLine_; }

  private:
    bool onCommandKey(const ftxui::Event& event);
    bool onBoardKey(const ftxui::Event& event);
    bool onMoveListKey(const ftxui::Event& event);
    bool onConsoleKey(const ftxui::Event& event);
    bool onAnalysisKey(const ftxui::Event& event);
    bool onMouse(const ftxui::Event& event);
    // `save`, `load`, `quit`, `help`: the actions the session leaves to the shell.
    void runShellAction(const Action& action);
    // Moves the selection to the game's cursor after the game changed.
    void followGame();
    // Every quit path: drops a marked restart first, then ends the loop.
    void quit();
    // The blocking half of a deferred restart, then ABOUT to the new engine.
    void performRestart();
    // Subset of kShellPanelOrder currently visible (for Tab cycling and focus handoff).
    [[nodiscard]] std::vector<Panel> visiblePanels() const;

    Session&                   session_;
    std::function<void()>      quit_;
    std::function<void()>      wake_;
    FileIo                     fileIo_;
    BoardTheme                 boardTheme_{BoardTheme::Ascii};
    bool                       splitFooter_{false};
    bool                       showMoves_{true};
    bool                       showConsole_{true};
    bool                       helpOpen_{false};
    std::string                helpTopic_;
    bool                       restartFramed_{false};  // the "restarting" frame was rendered
    ftxui::Box                 boardBox_;
    ftxui::Box                 movesBox_;
    ftxui::Box                 consoleBox_;
    ftxui::Box                 analysisBox_;
    Panel                      focus_{Panel::Board};
    bool                       commandActive_{false};
    BoardCursor                cursor_;
    int                        selected_{0};
    std::optional<std::size_t> analysisRow_;
    std::string                message_;
    std::string                notice_;
    ConsoleLog                 console_;
    CommandLine                commandLine_;
};

}  // namespace gomo::cli::tui
