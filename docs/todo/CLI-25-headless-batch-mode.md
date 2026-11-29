---
id: CLI-25-headless-batch-mode
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2, CLI-19-multi-protocol-wiring, CLI-24-cli-flags-help-load-aliases]
planning: gomo-cli-v2
---
# Headless batch mode (--batch / --script, plain text + --json)

## Scope
- Add `--batch` (read commands from stdin) and `--script <file>` (read from file) flags plus
  optional `--json` (JSONL output).
- Build a headless runner in `core/` + `main.cpp` that drives `Session` synchronously via
  `EventQueue` (no FTXUI screen), prints human-readable lines or JSONL events/results, and exits
  non-zero on parse/session/engine errors.
- Cover both plain-text and `--json` batch runs with fake-engine integration tests.

## Don't
- Do not link or initialize FTXUI when running in batch mode.

## Traps
- Wait cleanly for async requests (`go`, `analyze`, `cmd --until`) to reach terminal events before
  executing the next script line; handle engine crashes without hanging.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-25`.

## Evidence
2026-11-29:
- Added `--batch`, `--script <file>`, and `--json` flags (with mutual-exclusion and dependency
  checks) to `core/cli_args.{hpp,cpp}` and documented them in `usage()`.
- Added `core/batch_runner.{hpp,cpp}` (`BatchSignal`, `BatchOptions`, `BatchResult`, `runBatch()`)
  driving `Session` synchronously without FTXUI, waiting deterministically on `EventQueue` wakes
  for async commands (`go`, `analyze`, `cmd --until`), emitting plain text or JSONL, and returning
  non-zero on parse/session/engine error or engine crash.
- Wired headless execution in `tui/main.cpp` before `ScreenInteractive` is ever created.
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli25_'`: 4/4 passed.
  - `ctest --preset default --output-on-failure`: 252/252 passed (7 live skipped).
  - `cmake --build --preset tsan && ctest --preset tsan --no-tests=error --output-on-failure -R '^cli25_'`: 4/4 passed (0 races).
  - All dep, format, line-length, doc-comment, ctest-coverage, and harness checks passed.

## Links
`features/gomo-cli-v2/planning.md`, `apps/gomo-cli/core/session.hpp`
