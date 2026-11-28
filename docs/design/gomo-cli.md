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
    tui["gomo-cli (tui/)"] --> wiring["gomo_cli_engine (wiring/)"]
    tui --> ftxui["FTXUI (third_party/ftxui)"]
    wiring --> core["gomo_cli_core (core/)"]
    wiring --> lib["gomo::gomocup, engine, process, parse"]
    core --> gcore["gomo::core (ports, model, events)"]
```

| Target | Directory | May include | Must not include |
|---|---|---|---|
| `gomo_cli_core` (static) | `apps/gomo-cli/core` | `gomo/core/*`, the standard library | `ftxui/`, `gomo/gomocup`, `gomo/gtp`, `gomo/katagomo`, `gomo/process`, `wiring/`, `tui/` |
| `gomo_cli_engine` | `apps/gomo-cli/wiring` | the core, every libgomo module | `ftxui/` |
| `gomo-cli` (exe) | `apps/gomo-cli/tui` | everything above, FTXUI | nothing of the library may include it |

`scripts/check-cli-deps.sh` (ctest `cli01_deps`) proves the last column, and that no library file
refers to `apps/`. The app is built only with `GOMO_BUILD_CLI=ON` (the `default` and `tsan`
presets; OFF in `CMakeLists.txt`) on POSIX.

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
