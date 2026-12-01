---
id: CLI-11-gomo-cli-design
type: design
size: M
status: active
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library, CLI-01-cmake-skeleton-ftxui, EP-08-engine-profile-design, EP-10-cli-frames-tags-docs]
---
# gomo-cli design
Settled design of the gomo-cli app; lives with the code in `apps/gomo-cli/`. The full reasoning,
symbol map and risks are in `features/gomo-cli/planning.md` (approved 2026-11-28).

## Intent
A keyboard- and mouse-driven terminal analysis tool and headless batch runner for Gomoku engines
(`gomocup`, `gtp`, and `katagomo`), and the first real consumer of libgomo. It uses the public API
only and keeps the app core free of protocol, file-I/O, and TUI code, so other protocols and
renderers plug in without touching it.

## Structure

```mermaid
flowchart LR
    exe["gomo-cli (tui/main.cpp)"] --> tui["gomo_cli_tui (tui/)"]
    exe --> wiring["gomo_cli_engine (wiring/)"]
    tui --> core["gomo_cli_core (core/)"]
    tui --> ftxui["FTXUI (third_party/ftxui)"]
    wiring --> core
    wiring --> lib["gomo::gomocup, gtp, katagomo, engine, process, parse"]
    core --> gcore["gomo::core (ports, model, events)"]
    core --> profile["gomo::profile (profile model and loader)"]
    core --> threads["Threads::Threads"]
```

| Target | Directory | May include | Must not include |
|---|---|---|---|
| `gomo_cli_core` (static) | `apps/gomo-cli/core` | `gomo/core/*`, `gomo/profile/*`, `gomo/transport/transport.hpp` (CloseReason only) and the standard library. Links `Threads::Threads`. | `ftxui/`, `gomo/gomocup`, `gomo/gtp`, `gomo/katagomo`, `gomo/process`, `wiring/`, `tui/` |
| `gomo_cli_engine` (static) | `apps/gomo-cli/wiring` | the core, every libgomo module | `ftxui/` |
| `gomo_cli_tui` (static) | `apps/gomo-cli/tui` (panels, shell) | the core, FTXUI | `wiring/` |
| `gomo-cli` (exe) | `apps/gomo-cli/tui/main.cpp` | everything above | nothing of the library may include it |

`scripts/check-cli-deps.sh` (ctest `cli01_deps`) enforces all four layer rules: core and wiring
include no FTXUI, core includes no protocol/process/wiring/tui headers, no file in
`apps/gomo-cli/tui/` other than `main.cpp` includes `wiring/`, and no library file refers to
`apps/`. The app is built only with `GOMO_BUILD_CLI=ON` (the `default` and `tsan` presets; OFF in
`CMakeLists.txt`) on POSIX. See the [CLI usage guide](../../apps/gomo-cli/README.md) for flags,
keys, commands, batch mode and `--ext`.

## Interfaces
- Core to engine: `EnginePort` and `CommandPort` references only; protocol-specific commands and
  capability checks (`analyze`, `about`, `supports(Rules)`, extension-file commands) come from a
  `ProtocolCommands` object provided by `wiring/` (`GomocupProtocol`, `GtpProtocol`,
  `KataGomoProtocol`) behind `engineFactory()` / `openEngineLink()`.
- Engine threads to UI / batch: one `EventQueue` (core) holding engine events, raw `>>`/`<<` lines
  and close notices, with a generation number per engine stack. Producers only push and call an
  injected non-blocking `wake()`; the TUI's `wake()` is `ScreenInteractive::PostEvent` (tested
  under tsan by `cli01_wake`), and headless batch mode (`core/batch_runner.{hpp,cpp}`) uses
  `BatchSignal::notify()` without initializing FTXUI. All state changes happen on the UI/batch
  thread.
- TUI to core: key/mouse events and command-line text become `Action` values; panels render plain
  view-model structs; `tui::Shell` accepts injected `FileIo` callbacks for filesystem-free
  `save`/`load` unit testing.

## Engine profiles

- Startup reads `--ext` files and passes their text to `profile::load`. The CLI keeps the
  `rule` and `layout` heads, built-in command name checks and conversion of board notation
  into typed coordinates. [Extension loader](../../apps/gomo-cli/core/extension_file.cpp)
- Gomocup wiring builds profile commands, line parsers and frames. The parser and framer
  protect the built-in ABOUT reply used to identify the engine and finish a stop nudge.
  With GTP or KataGomo, loading reports each ignored frame, and profile commands return
  `Unsupported`. [Engine profile design](engine-profile.md)
- TUI and batch `help <command>` show the profile command's arguments and optional `doc`
  text. [Help formatting](../../apps/gomo-cli/core/extension_file.cpp)
- `Session` keeps the latest `gomo.cell` note per cell, `gomo.status` value per key and
  `gomo.progress` report for the active request. The Analysis panel displays these reports.
  The board overlays cell marks only when the analysis belongs to the current position.
  Other profile tags appear in the custom rows. Displayed engine text goes through
  `escapeControls`. [Standard reports](../../apps/gomo-cli/core/standard_tags.hpp) ·
  [View models](../../apps/gomo-cli/core/view_models.cpp)

## Trade-offs
- Vendoring FTXUI grows the repo by about 1.2 MB, but keeps the default preset offline and pinned.
- One queue for all producers gives the console a total order of lines and events at the cost of
  one mutex per push.
- Request sinks live until the engine stack is destroyed, which costs a few bytes per request and
  keeps them available during shutdown. The stack closes `RawLogTransport` before destroying
  `DeadlineEngine`, so the relay can process events emitted during close.
  [Session lifecycle](architecture.md#session-lifecycle)

## Decisions after the planning
The planning is frozen; these owner decisions (2026-11-28) change what it says. Details are in
each todo's Evidence.
- `analyze <coord> [<coord>...]` analyzes exactly the given cells; bare `analyze` is a parse
  error (CLI-08).
- gomo-cli never sends `YXSHOWINFO`; `apps/gomo-cli/examples/rapfi.ext` offers it as `showinfo`
  (it puts Rapfi V3 into GUI mode) (CLI-08, CLI-09).
- Extension commands take `setup=position` to send START and YXBOARD first (CLI-09).
- A relative engine path with `/` is resolved from the caller's directory before the child's
  chdir, in ProcessTransport (CLI-12).
- Engine text shown on the terminal goes through one `escapeControls`: C0, DEL, C1 and every
  byte that is not valid UTF-8 become `\xNN`, in the console too; the engine name is capped at
  64 characters (CLI-13, owner 2026-11-28).
- `engine restart` draws "restarting" first: the shell marks the restart and `render()` posts
  the wake that runs it; while marked every engine action, `stop` included, is refused, and a
  quit before the frame cancels it (CLI-16, owner 2026-11-28).
- The Analysis panel lists the latest non-standard CustomEvent per tag (excluding `about`) for the
  active request only, so a plain `cmd`'s events are not listed; rows stay for another
  position, like the table; at most 4 rows (CLI-14, owner 2026-11-28).

## Decisions in v2 (`gomo-cli-v2`, owner-approved 2026-11-29)
- Board rendering defaults to Unicode (`●`/`○`/hoshi on 15x15 and 19x19) in `gomo-cli` with
  `--ascii` fallback; `renderBoard()` keeps `BoardTheme::Ascii` as its default argument (CLI-20).
- `Panel::Analysis` joins `kShellPanelOrder` (`Board -> MoveList -> Console -> Analysis`); `a`
  stays a direct shortcut; `m`/`c` toggle MoveList and Console with focus handoff; narrow terminals
  fall back to a vertical stack; status bar state badges are color-coded and key hints sit on a
  dedicated footer line (CLI-21).
- Core analysis-unsupported status uses protocol-neutral text (`"analysis unsupported"`); `:rule`
  validates inline via `ProtocolCommands::supports(Rules)` (CLI-18).
- Headless batch mode (`--batch` / `--script <file>`) outputs plain text by default with optional
  `--json` JSONL output, running `Session` without FTXUI (CLI-25).
- Basic FTXUI mouse clicks (panel focus, board cell move/play, move list row, analysis row) and the
  `?` / `:help` overlay are supported in `tui::Shell` (CLI-23).
