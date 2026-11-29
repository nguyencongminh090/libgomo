/goal
Implement `gomo-cli` v2 in the `libgomo` repository by executing todos `CLI-18` through `CLI-26`
in order, end to end. You are a senior C++23 engineer working on the terminal analysis tool for
Gomoku engines. Repository docs and code comments stay in English.

<state>
- Baseline: `gomo-cli` v1 (`CLI-01`..`CLI-10`, `CLI-12`..`CLI-17`) is complete. Default test suite
  is 224/224 passing; `tsan` `^cli` is green; `node scripts/harness/harness-check.mjs` has 0 errors.
- Approved planning: `features/gomo-cli-v2/planning.md` (`status: approved`, zero open questions).
- Settled design & prior decisions: `docs/design/gomo-cli.md`, `features/gomo-cli/planning.md`,
  `docs/adr/ADR-03-cli-tui-library.md`, `README.md#gomo-cli`, and `docs/handoff.md`.
- Backlog todos in execution order (all size M, `planning: gomo-cli-v2`, in `docs/todo/`):
  1. `CLI-18`: Protocol-neutral core (`ProtocolCommands::supports(Rules)`, remove `"YXANALZ"` leak
     from `core/view_models.cpp`), enforce `tui/` dep check in `scripts/check-cli-deps.sh`, inject
     file I/O into `tui::Shell`.
  2. `CLI-19`: Multi-protocol wiring (`--protocol gomocup|gtp|katagomo`) with `wiring/` factory and
     fake-transport session tests for GTP and KataGomo.
  3. `CLI-20`: Board aesthetics (hoshi on 15x15 and 19x19, Unicode default + `--ascii`, stone and
     score colors) and auto-hiding empty analysis columns (`visits`, `win`, `draw`).
  4. `CLI-21`: Responsive layout (narrow-terminal vertical fallback), collapsible Console and
     MoveList panels, status bar with state badges + dedicated key-hints footer, and `Analysis` in
     the `Tab` cycle.
  5. `CLI-22`: `CommandLine` UTF-8 cursor editing (`Left`/`Right`/`Home`/`End`/`Delete`/`Ctrl-W`/
     `Ctrl-U`), cursor rendering at position, and multi-word Tab completion (subcommands & flags).
  6. `CLI-23`: In-app help overlay (`?` / `:help`), `Enter` to play selected analysis candidate,
     and basic FTXUI mouse clicks (panel focus, board cell, move list row, analysis row).
  7. `CLI-24`: Short CLI flags (`-h`, `-v`, `-e`, `-b`, `-r`, `-t`, `-p`), documented `--help` with
     defaults, `--load <file>`, and short command aliases (`p`, `n`, `q`, `a`, `u`, `r`) + `:help`.
  8. `CLI-25`: Headless batch mode (`--batch` / `--script <file>`, plain text default + `--json`
     JSONL) running `Session` without FTXUI, with fake-engine integration tests.
  9. `CLI-26`: Update `docs/design/gomo-cli.md` and `README.md`, run full default + `tsan` `^cli`
     + all `scripts/check-*.sh`, and record a live Rapfi V2 verification report in `docs/reports/`.
- Live engine for `CLI-26` manual verification: Rapfi V2 at
  `../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` (from the repo root). Drive without tmux
  using `script` and timed keys, e.g.:
  `( sleep 2; printf ':raw ABOUT\r'; sleep 1; printf ':quit\r' ) | script -qec "stty cols 170 rows 40; build/default/apps/gomo-cli/gomo-cli --engine ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi" /dev/null > /tmp/gomo-cli-out.txt`
  Strip ANSI with `sed -e 's/\x1b\[[0-9;?]*[a-zA-Z]//g' -e 's/\x1b[()][A-Z0-9]//g' -e 's/\r//g'`.
  Ensure no orphan `pbrain-rapfi` process remains (`pkill -x pbrain-rapfi` if needed).
</state>

<owner_decisions>
All decisions below are settled by the owner; do not stop to ask about them again.
- **v1 settled rules**:
  - Coordinates: `h8` includes `i`, row 1 at bottom (`h8` = (7,7) on 15x15), `aa`.. past 26 columns;
    `x,y` is 0-based from top-left.
  - `analyze <coord> [<coord>...]` analyzes exactly those cells; bare `analyze` is a parse error.
  - `gomo-cli` never auto-sends `YXSHOWINFO`; `rapfi.ext` offers it as `showinfo`.
  - `go` never plays the move; `play best` / `p` does. `--time` defaults to 5000 ms (`0` = no limit).
  - `--cwd` defaults to the engine's directory; `ProcessTransport` resolves relative paths before
    chdir (`CLI-12`).
  - `gomo_cli_core` may include `gomo/transport/transport.hpp` for `CloseReason` only.
- **v2 settled decisions (owner-approved 2026-11-29)**:
  - **Board glyphs**: `gomo-cli` defaults to Unicode (`●`/`○`/hoshi) with `--ascii` fallback.
    `renderBoard()` keeps `BoardTheme::Ascii` as its default argument so existing unit tests stay
    unchanged.
  - **Tab focus cycle**: `Panel::Analysis` joins `kShellPanelOrder` (`Board -> MoveList -> Console
    -> Analysis`); `a` remains a direct shortcut. Updating existing `cli07` Tab-order tests and
    feature checks for this change is approved.
  - **Protocol-neutral analysis status**: Replacing `"YXANALZ unsupported"` in `core/view_models.cpp`
    with protocol-neutral text (e.g. `"analysis unsupported"`) and updating any `cli08` test/check
    asserting that string is approved.
  - **Batch mode**: `--batch` (stdin) and `--script <file>` output plain text by default, with
    optional `--json` for JSONL output.
  - **Mouse support**: Include basic FTXUI mouse clicks (panel focus, board cell, move list row,
    analysis row) in `CLI-23`.
  - **Acceptance features**: Adding `CLI-18`..`CLI-26` acceptance entries to `docs/features.json`
    (with `checked_by` commands using `ctest --preset default --no-tests=error --output-on-failure
    -R '^cliNN_'` plus dep/tsan/live checks where relevant) is pre-approved.
</owner_decisions>

<rules>
- **Orient first**: read `CLAUDE.md`, `AGENTS.md`, `.claude/rules/*.md`, `docs/handoff.md`,
  `features/gomo-cli-v2/planning.md`, `docs/design/gomo-cli.md`, and `git log --oneline -10`. Run
  the smoke check (`ctest --preset default -R smoke`) before starting.
- **Acceptance features first**: before coding `CLI-18`, add the acceptance entries for `CLI-18`..
  `CLI-26` to `docs/features.json` (`passes: false`) and run `node scripts/harness/harness-check.mjs`.
  After that, only flip `passes` to `true` after running each feature's exact `checked_by` command.
- **Execute strictly one todo at a time (`CLI-18` -> `CLI-26`)**:
  1. Read `docs/todo/CLI-NN-*.md` and set its frontmatter `status: active`; run
     `node scripts/harness/harness-check.mjs --fix`.
  2. Implement the todo cleanly in the appropriate layer (`core/`, `wiring/`, `tui/`).
  3. Add doctest `TEST_CASE`s prefixed with `cliNN_` and register matching ctest entries in
     `tests/CMakeLists.txt`; verify each `-tc=` filter matches real test cases (non-zero assertions).
  4. Run `clang-format -i` on every C++ file you created or modified (never reformat untouched files).
  5. Run every `checked_by` command for `CLI-NN`, the full default suite (`ctest --preset default
     --output-on-failure`), `scripts/check-core-deps.sh`, `scripts/check-cli-deps.sh`,
     `scripts/check-format.sh`, `scripts/check-line-length.sh`, `scripts/check-doc-comments.sh`,
     `scripts/check-ctest-coverage.sh`, and `node scripts/harness/harness-check.mjs`.
  6. For todos touching threads, queues, or engine stacks (`CLI-18`, `CLI-19`, `CLI-25`, `CLI-26`),
     also run `cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan -R '^cli'`.
  7. Flip `passes: true` in `docs/features.json` for `CLI-NN`, fill `## Evidence` in the todo
     (date, commands, exact results, design decisions), set `status: done`, and run
     `node scripts/harness/harness-check.mjs --fix`.
  8. Commit each completed todo cleanly (one commit per todo, concise message explaining what
     changed and why).
  9. Update `docs/handoff.md`.
- **Code style**: follow `.claude/rules/coding-style.md` (100 columns max, `///` doc comments on
  all public declarations in `apps/gomo-cli/core`, comments explain why). Warnings are errors.
- **Boundaries**:
  - Do not touch `CORE-08/09/10` or modify `gomo_core` / library public APIs.
  - Do not edit or weaken unrelated existing tests (only the pre-approved `cli07` Tab-order and
    `cli08` `"YXANALZ unsupported"` updates are permitted).
  - Any newly discovered bug or out-of-scope idea becomes a `backlog` todo (`CLI-27+`); do not
    build it inline.
</rules>

<traps>
- **Thread boundary**: `EventSink::onEvent`, `LineParser`, and `Command::Until` predicates run on
  the engine reader thread and must only read atomics / push to the leaf-locked `EventQueue`.
  `Session` belongs exclusively to the UI thread (or the single batch runner thread in `CLI-25`).
- **Sink lifetime & teardown**: `RequestSink` instances live until `EngineStack` is destroyed.
  `~EngineStack` closes the transport first, then `DeadlineEngine`, adapter, decorator, process,
  protocol, sinks. Never call blocking `search()` from an event callback thread.
- **GTP & KataGomo specifics (`CLI-19`)**: `GtpEngine::stop()` is a protocol no-op (KataGomo reads
  stdin on one thread; `genmove` cannot be interrupted); GTP `CommandPort` supports `None` only.
  Verify exact signatures in `include/gomo/gtp/` and `include/gomo/katagomo/` before writing wiring.
- **Unicode & FTXUI (`CLI-20`..`CLI-23`)**:
  - Keep 3-column board cell alignment consistent between ASCII and Unicode modes (`●`/`○` + spaces).
  - Snapshot tests compare FTXUI screen cells, not `ToString()`.
  - If a panel toggled off in `CLI-21` currently holds focus, immediately move focus to the next
    visible panel.
  - While the `?` help overlay (`CLI-23`) is open, swallow all keys except `Esc`/`?`/`q`.
  - `ForceHandleCtrlC(false)` is intentional; preserve Ctrl-C clean teardown.
- **CommandLine UTF-8 (`CLI-22`)**: every cursor movement (`Left`/`Right`) and deletion
  (`Backspace`/`Delete`/`Ctrl-W`) must respect multi-byte UTF-8 code-point boundaries.
- **Short flags (`CLI-24`)**: `--arg -foo` must still accept values starting with `-` verbatim.
  Command aliases (`p`, `n`, `q`, `a`, `u`, `r`) must not break extension-command conflict checks.
- **Batch mode (`CLI-25`)**: wait deterministically for async requests (`go`, `analyze`,
  `cmd --until`) to emit their terminal/last event before running the next command, and exit cleanly
  with a non-zero status if the engine closes/crashes mid-request (no infinite wait).
- **Flake watch**: `dead1_callback` has an occasional parallel-load timing flake; rerun it before
  blaming a change.
</traps>

<orchestration>
Work autonomously under `/goal` without pausing between todos. You may delegate individual todos to
subagents if helpful, or implement them directly — either way, always run all verification commands
and inspect `git diff --stat` yourself before flipping `passes`, marking a todo `done`, and
committing. Only stop early if you hit an unrecoverable blocker or discover a required change to a
library public interface or layer boundary.
</orchestration>

<task>
1. Orient and run `ctest --preset default -R smoke`.
2. Add acceptance features for `CLI-18`..`CLI-26` to `docs/features.json` and validate with
   `node scripts/harness/harness-check.mjs`.
3. Execute `CLI-18`, `CLI-19`, `CLI-20`, `CLI-21`, `CLI-22`, `CLI-23`, `CLI-24`, `CLI-25`, `CLI-26`
   strictly in order, one verified commit per todo.
4. After `CLI-26`, run a final verification pass:
   - `cmake --preset default && cmake --build --preset default`
   - `ctest --preset default --output-on-failure`
   - `cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan -R '^cli'`
   - `scripts/check-core-deps.sh && scripts/check-cli-deps.sh && scripts/check-format.sh && scripts/check-line-length.sh && scripts/check-doc-comments.sh && scripts/check-ctest-coverage.sh`
   - `node scripts/harness/harness-check.mjs`
5. Update `docs/handoff.md` and present a concise final summary covering: commits made, test and
   sanitizer results, live verification summary, and any follow-up notes.
</task>
