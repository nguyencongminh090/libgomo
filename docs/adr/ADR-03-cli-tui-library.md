---
id: ADR-03-cli-tui-library
type: adr
size: L
status: active
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
---
# gomo-cli renders with FTXUI, vendored in third_party/ftxui
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
gomo-cli (planning `gomo-cli`) is a full-screen TUI with focusable panels, a cursor board, a
scrollable coloured log, a command line with history and completion, and live updates from
engine threads. The TUI library is hard to swap once panels are written against it. Constraints:

- C++23, warnings as errors (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`) on our
  targets; the library's own warnings must not fail the build.
- `cmake --preset default` builds the CLI with no network access to the build (success criterion
  of the planning). A library-only build must not need the TUI library (`GOMO_BUILD_CLI` OFF).
- Engine events arrive on the reader and watchdog threads; the UI loop needs a non-blocking,
  thread-safe wake-up.
- View rendering should be testable without a terminal (doctest in ctest, also under tsan).
- Only the TUI layer (`apps/gomo-cli/tui`) may see the library; the app core must not.

## Options

| Criterion | FTXUI | ncurses (6.6 installed) | Plain ANSI renderer |
|---|---|---|---|
| API | C++17, value-type Elements and Components, MIT | C API, global state (`stdscr`), X/Open | ours to write |
| Layout, focus, boxes | flexbox-like DOM, `Container::Horizontal/Vertical`, focus and Tab built in, borders, tables | windows and panels by hand, focus by hand | all by hand |
| Unicode width, colours | handled (wide glyphs, 256 colours, true colour) | `ncursesw` handles width; colour pairs limited | by hand (wcwidth, SGR codes) |
| Input decoding | keys, arrows, Shift-Tab, mouse, resize parsed | `keypad()` + `getch`; Shift-Tab is `KEY_BTAB` | escape sequences, termios raw mode, SIGWINCH by hand |
| Cross-thread wake | `ScreenInteractive::PostEvent` / `Post` (documented as callable from other threads; to be confirmed under tsan in CLI-01) | not thread-safe: needs a self-pipe and `poll` around `getch` | self-pipe, ours |
| Testing without a terminal | `Render(screen, element)` + `screen.ToString()` gives a string snapshot | needs a pty or `newterm` on a fake fd | ours to design |
| Dependency | source build (~3 libs: screen, dom, component) | system library, `find_package(Curses)` | none |
| Risk | upstream API changes between majors; pinned tag | portable but low-level; most UI code is ours | largest amount of untested code: input, diffing, width |

ncurses avoids a vendored dependency but leaves focus, layout, widgets and thread wake-up to us,
and its global state makes snapshot tests awkward. A plain ANSI renderer has no dependency and
the largest hand-written surface (raw mode, key decoding, resize, diff rendering, Unicode width),
where bugs would hide the library being showcased. FTXUI gives the component and focus model the
feature list needs and renders to a string for tests.

Getting FTXUI: **vendored** (copy of a release tag in `third_party/ftxui/`, as doctest is) vs
**FetchContent** (download at configure time, pinned by tag and hash).

| | Vendored | FetchContent |
|---|---|---|
| Offline `cmake --preset default` | yes | no (needs network on first configure, or `FETCHCONTENT_SOURCE_DIR_FTXUI`) |
| Reproducible | yes, in git | yes with a hash, if the host stays up |
| Repo size | grows (sources only; examples, docs and tests left out) | none |
| Upgrade | replace the folder, bump `VERSION` | bump tag and hash |
| Matches the repo | yes (doctest is vendored) | new pattern |

## Decision
Use FTXUI, vendored in `third_party/ftxui/` at one pinned release tag:

- Copy only `include/`, `src/`, `cmake/` and `CMakeLists.txt`, plus `LICENSE` (MIT) and a
  `VERSION` file with the tag and upstream commit. Never edit the copy; a needed patch is a new
  ADR or an upstream fix.
- `apps/gomo-cli/CMakeLists.txt` adds it with `add_subdirectory(... EXCLUDE_FROM_ALL SYSTEM)`
  (CMake 3.25) and `FTXUI_BUILD_EXAMPLES/DOCS/TESTS OFF`, `FTXUI_ENABLE_INSTALL OFF`.
  `gomo_enable_warnings` is not applied to FTXUI targets; SYSTEM keeps its headers out of our
  warnings.
- Only the `gomo-cli` executable target (`apps/gomo-cli/tui`) links `ftxui::component`,
  `ftxui::dom` and `ftxui::screen`. `scripts/check-cli-deps.sh` fails if any file in
  `apps/gomo-cli/core` or `apps/gomo-cli/wiring` includes `ftxui/`.
- The UI wake-up is `ScreenInteractive::PostEvent(Event::Custom)`, injected into the core as a
  `std::function<void()>`. CLI-01 adds a tsan test that posts from another thread; if FTXUI's
  posting turns out not to be thread-safe, the wake-up becomes a self-pipe read by the loop and
  this ADR is superseded.

## Consequences
- The default preset builds FTXUI too (longer first build, offline). Library consumers who leave
  `GOMO_BUILD_CLI` OFF never see it.
- Panels are FTXUI Components; view-models stay plain data in the core, so a renderer swap
  rewrites only `apps/gomo-cli/tui`.
- Board, console and status snapshot tests render to an `ftxui::Screen` string in ctest, with
  no terminal.
- Upgrading FTXUI is a deliberate change: replace the folder, update `VERSION`, rerun the
  snapshot tests (they catch rendering changes).
- `check-format.sh` and `check-line-length.sh` keep skipping `third_party/`.
