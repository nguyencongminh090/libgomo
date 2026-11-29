---
id: gomo-cli-v2
type: planning
size: L
status: approved
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli, CLI-11-gomo-cli-design, ADR-03-cli-tui-library]
---
# gomo-cli v2: visual polish, UX ergonomics, CLI/batch mode, and multi-protocol wiring

Size L: crosses `core/`, `tui/`, and `wiring/`, adds new CLI flags and a headless batch mode,
extends `ProtocolCommands` and `wiring/` for multiple protocols (`gomocup`, `gtp`, `katagomo`),
and hardens the `tui/` dependency boundary.

## Goal

Upgrade `gomo-cli` from its v1 baseline (`gomo-cli`, CLI-01..17) across three tracks:

1. **Track A — TUI Polish & UX Pack**
   - **Board aesthetics**: Star points (hoshi) on standard 15x15 and 19x19 boards, distinct stone
     colors, and an optional Unicode theme (`●`/`○`/hoshi) alongside ASCII.
   - **Responsive layout & panel toggles**: Collapsible Console and MoveList panels, plus a narrow-
     terminal vertical fallback when width cannot comfortably fit all three columns.
   - **Analysis readability**: Auto-hide empty metric columns (`visits`, `win`, `draw`) so the PV
     column gets more horizontal space; color positive/negative/mate scores.
   - **Status bar & footer**: Color-coded engine-state badges and a dedicated key-hints footer line
     so errors/long engine names never clip hints.
   - **In-app help (`?` / `:help`)**: Overlay listing keybindings, built-in commands, and loaded
     `--ext` commands.
   - **Command-line editing & completion**: Cursor movement (`Left`/`Right`/`Home`/`End`),
     `Delete`, `Ctrl-W`, `Ctrl-U`, and second-word completion (subcommands, flags, file paths).
   - **Analysis & navigation ergonomics**: `Enter` on a selected candidate row plays that move;
     optional mouse support via FTXUI.

2. **Track B — CLI Flags & Headless Batch Mode**
   - **Short flags & richer `--help`**: Standard short aliases (`-h`, `-v`, `-e`, `-b`, `-r`, `-t`,
     `-p`), documented defaults in `usage()`, and `--load <file>` to open a saved game at startup.
   - **Command aliases & `:help`**: Short aliases for frequent commands (`p`, `n`, `q`, `a`, `u`,
     `r`) and `:help [command]`.
   - **Headless batch mode (`--batch` / `--script <file>`)**: Runs a command script against the
     engine without FTXUI, printing structured results and exiting non-zero on error.

3. **Track C — Multi-Protocol & Architecture**
   - **Remove protocol leakage in `core/`**: Replace hardcoded `"YXANALZ unsupported"` in
     `core/view_models.cpp` with protocol-neutral text; add `ProtocolCommands::supports(Rules)` so
     `:rule` validates inline instead of failing only at `:go`.
   - **Multi-protocol wiring (`--protocol gomocup|gtp|katagomo`)**: Introduce a `wiring/` protocol
     factory dispatching to `GomocupEngine`, `GtpEngine`, and `KataGomoEngine` behind `EngineLink`.
   - **Enforce `tui/` dependency boundary**: Extend `scripts/check-cli-deps.sh` so no file in
     `apps/gomo-cli/tui/` (except `main.cpp`) may include `wiring/`.
   - **Testability & decomposition**: Inject file I/O (`save`/`load`) into `Shell` so `Shell` stays
     pure UI logic; keep `Session` modular as batch mode and multi-protocol support land.

## Non-goals

- Changing `gomo_core` or breaking any existing library API or `scripts/check-core-deps.sh`.
- Persistent user config files (`~/.config/gomo-cli/...`) or custom theme files.
- Windows support (`ProcessTransport` remains POSIX-only).
- Live-testing GTP or KataGomo against real binaries (no real GTP/KataGomo binary is present;
  fake-transport integration tests cover them, matching the library's GTP/KataGomo test strategy).

## Constraints

- All existing 224 ctest cases remain green unless an owner-approved acceptance update is recorded
  in `docs/features.json`.
- `gomo_cli_core` stays free of FTXUI, protocol, process, and file-I/O headers.
- `scripts/check-cli-deps.sh`, `scripts/check-format.sh`, `scripts/check-line-length.sh`,
  `scripts/check-doc-comments.sh`, and `ctest --preset tsan -R '^cli'` stay green after every todo.
- Split approved work into M-size todos (`CLI-18`..`CLI-26`, each with `planning: gomo-cli-v2`),
  keeping the build green after each todo.

## Options

- **Option 1 — One big rewrite**: Rework TUI, CLI parser, and wiring together. Rejected: high risk
  of breaking existing tests and violating the small-todo rule.
- **Option 2 — Three sequential tracks split into M-size todos** (Track C architecture cleanup
  first or in parallel with Track A TUI polish, then Track B flags/batch mode): Keeps every commit
  reviewable and every existing test green at each step.

## Decision

Adopt **Option 2**, starting with the architecture cleanup (so `core/` is protocol-neutral before
adding new commands/flags), then TUI polish & UX, then CLI flags & batch mode.

### Settled design choices (owner-approved 2026-11-29)

- **Board glyphs**: `gomo-cli` defaults to Unicode (`●`/`○`/hoshi) with `--ascii` fallback;
  `renderBoard()` keeps ASCII as its default argument so existing rendering unit tests stay intact.
- **Focus cycling**: `Analysis` joins the `Tab` cycle (`Board -> MoveList -> Console -> Analysis`);
  `a` remains a direct shortcut. Existing `cli07` Tab-order checks are updated accordingly.
- **Batch mode output**: Plain text by default, with optional `--json` for JSONL output.
- **Mouse support**: Basic FTXUI mouse clicks (board cell, move list row, analysis row) included in
  `CLI-23`.

### Proposed todo breakdown (all size M, `planning: gomo-cli-v2`)

| Code | Track | Summary |
|---|---|---|
| `CLI-18` | C | Protocol-neutral core (`supports(Rules)`, remove `"YXANALZ"` leak), enforce `tui/` dep check, inject `Shell` file I/O |
| `CLI-19` | C | Multi-protocol wiring (`--protocol gomocup\|gtp\|katagomo`) with fake-transport session tests |
| `CLI-20` | A | Board aesthetics (hoshi, Unicode default + `--ascii`, stone/score colors) and auto-hiding empty analysis columns |
| `CLI-21` | A | Responsive layout, collapsible Console/MoveList panels, dedicated status/footer bars, and `Analysis` in `Tab` cycle |
| `CLI-22` | A | CommandLine cursor editing (`Left`/`Right`/`Home`/`End`/`Delete`/`Ctrl-W`/`Ctrl-U`) and multi-word Tab completion |
| `CLI-23` | A | In-app help overlay (`?` / `:help`), `Enter` to play selected analysis candidate, and basic FTXUI mouse clicks |
| `CLI-24` | B | Short CLI flags, documented `--help`, `--load <file>`, and command aliases |
| `CLI-25` | B | Headless batch mode (`--batch` / `--script <file>`, plain text + `--json`) without FTXUI |
| `CLI-26` | All | Update `docs/design/gomo-cli.md`, `README.md`, and run tsan + live verification |

## Open questions
