---
id: CLI-11-gomo-cli-design
type: design
size: M
status: active
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library, CLI-01-cmake-skeleton-ftxui]
---
# gomo-cli design
Settled design of the gomo-cli app; lives with the code in `apps/gomo-cli/`. The full reasoning,
symbol map and risks are in `features/gomo-cli/planning.md` (approved 2026-11-28).

## Intent
A keyboard-driven terminal analysis tool for Gomocup engines and the first real consumer of
libgomo. It uses the public API only and keeps the app core free of protocol and TUI code, so
other protocols and renderers plug in without touching it.

## Structure

```mermaid
flowchart LR
    exe["gomo-cli (tui/main.cpp)"] --> tui["gomo_cli_tui (tui/)"]
    exe --> wiring["gomo_cli_engine (wiring/)"]
    tui --> core["gomo_cli_core (core/)"]
    tui --> ftxui["FTXUI (third_party/ftxui)"]
    wiring --> core
    wiring --> lib["gomo::gomocup, engine, process, parse"]
    core --> gcore["gomo::core (ports, model, events)"]
```

| Target | Directory | May include | Must not include |
|---|---|---|---|
| `gomo_cli_core` (static) | `apps/gomo-cli/core` | `gomo/core/*`, `gomo/transport/transport.hpp` (CloseReason only), the standard library; links `Threads` | `ftxui/`, `gomo/gomocup`, `gomo/gtp`, `gomo/katagomo`, `gomo/process`, `wiring/`, `tui/` |
| `gomo_cli_engine` (static) | `apps/gomo-cli/wiring` | the core, every libgomo module | `ftxui/` |
| `gomo_cli_tui` (static) | `apps/gomo-cli/tui` (panels, shell) | the core, FTXUI | `wiring/` |
| `gomo-cli` (exe) | `apps/gomo-cli/tui/main.cpp` | everything above | nothing of the library may include it |

`scripts/check-cli-deps.sh` (ctest `cli01_deps`) proves the last column for the core and the
wiring, and that no library file refers to `apps/`. `gomo_cli_tui` does not link
`gomo_cli_engine`, but the include path `apps/gomo-cli` is public, so only review keeps
`tui/` (other than `main.cpp`) from including `wiring/` headers. The app is built only with `GOMO_BUILD_CLI=ON` (the `default`
and `tsan` presets; OFF in `CMakeLists.txt`) on POSIX. Usage (flags, keys, commands, `--ext`):
[README](../../README.md#gomo-cli).

## Interfaces
- Core to engine: `EnginePort` and `CommandPort` references only; protocol-specific commands
  (YXANALZ, ABOUT, extension-file commands) come from a `ProtocolCommands` object the wiring
  provides.
- Engine threads to UI: one `EventQueue` (core) holding engine events, raw `>>`/`<<` lines and
  close notices, with a generation number per engine stack. Producers only push and call an
  injected non-blocking `wake()`; the TUI's `wake()` is `ScreenInteractive::PostEvent`, which is
  thread-safe (FTXUI v7.0.3 `app.cpp` posts through its mutex-protected task queue; tested under
  tsan by `cli01_wake`). All state changes happen on the UI thread.
- TUI to core: key events and command-line text become `Action` values; panels render plain
  view-model structs.

## Trade-offs
- Vendoring FTXUI grows the repo by about 1.2 MB, but keeps the default preset offline and pinned.
- One queue for all producers gives the console a total order of lines and events at the cost of
  one mutex per push.
- Request sinks live until the engine stack is destroyed, which costs a few bytes per request and
  rules out a late event reaching a freed sink.

## Decisions after the planning
The planning is frozen; these owner decisions (2026-11-28) change what it says. Details are in
each todo's Evidence.
- `analyze <coord> [<coord>...]` analyzes exactly the given cells; bare `analyze` is a parse
  error (CLI-08).
- gomo-cli never sends `YXSHOWINFO`; `apps/gomo-cli/examples/rapfi.ext` offers it as `showinfo`
  (it puts Rapfi V3 into GUI mode) (CLI-08, CLI-09).
- The Analysis panel opens with `a` and is not in the Tab cycle (CLI-08).
- Extension commands take `setup=position` to send START and YXBOARD first (CLI-09).
- A relative engine path with `/` is resolved from the caller's directory before the child's
  chdir, in ProcessTransport (CLI-12).
- Engine text shown on the terminal goes through one `escapeControls`: C0, DEL, C1 and every
  byte that is not valid UTF-8 become `\xNN`, in the console too; the engine name is capped at
  64 characters (CLI-13, owner 2026-11-28).
- `engine restart` draws "restarting" first: the shell marks the restart and `render()` posts
  the wake that runs it; while marked every engine action, `stop` included, is refused, and a
  quit before the frame cancels it (CLI-16, owner 2026-11-28).
- The analysis panel lists the latest parse-rule CustomEvent per tag (never `about`) for the
  active request only, so a plain `cmd`'s events are not listed; rows stay for another
  position, like the table; at most 4 rows (CLI-14, owner 2026-11-28).
