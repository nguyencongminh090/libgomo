// The gomo-cli shell (TUI layer): panel layout, keyboard focus and key -> Action mapping over one
// Session. UI thread only; it holds UI state (focus, board cursor, move list selection) and
// renders view-models built from the session on every frame.
//
// Extending (CLI-07/08): add the panel to core Panel and the order passed to nextPanel(), render
// it in render(), and route its keys in onEvent(). Every game or engine change goes through
// dispatch() (an Action) or a Session method, never through FTXUI state.
#pragma once

#include <functional>
#include <string>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include "core/command_parser.hpp"
#include "core/session.hpp"
#include "core/ui_state.hpp"

namespace gomo::cli::tui {

/// Keyboard focus, board cursor and move list selection over one Session.
class Shell {
  public:
    /// `session` must outlive the shell; `quit` ends the app loop (q, Ctrl-C, a Quit action).
    Shell(Session& session, std::function<void()> quit);

    /// Drains the session's event queue (Session::processEvents). Call on every event and frame.
    void drain();
    /// Handles one key or wake event; true when it was used. Drains first.
    bool onEvent(const ftxui::Event& event);
    /// Builds the whole screen from fresh view-models.
    [[nodiscard]] ftxui::Element render();

    /// Carries out `action` through the session; a refusal is shown on the status line.
    void dispatch(const Action& action);

    /// The panel holding the keyboard focus.
    [[nodiscard]] Panel focus() const noexcept { return focus_; }
    /// The board cursor.
    [[nodiscard]] const BoardCursor& cursor() const noexcept { return cursor_; }
    /// The selected move list row (a ply, 0 is the empty board).
    [[nodiscard]] int selected() const noexcept { return selected_; }
    /// The last refusal or error shown on the status line; empty when the last action worked.
    [[nodiscard]] const std::string& message() const noexcept { return message_; }

  private:
    bool onBoardKey(const ftxui::Event& event);
    bool onMoveListKey(const ftxui::Event& event);
    // Moves the selection to the game's cursor after the game changed.
    void                         followGame();
    [[nodiscard]] ftxui::Element statusLine() const;

    Session&              session_;
    std::function<void()> quit_;
    Panel                 focus_{Panel::Board};
    BoardCursor           cursor_;
    int                   selected_{0};
    std::string           message_;
};

}  // namespace gomo::cli::tui
