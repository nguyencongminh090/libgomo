---
id: CLI-18-protocol-neutral-core-deps-io
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2, CLI-11-gomo-cli-design]
planning: gomo-cli-v2
---
# Protocol-neutral core, tui dep check, and injected Shell file I/O

## Scope
- Replace hardcoded `"YXANALZ unsupported"` in `apps/gomo-cli/core/view_models.cpp` with
  protocol-neutral text (e.g. `"analysis unsupported"` or a label provided by `ProtocolCommands`).
- Add `ProtocolCommands::supports(const Rules&)` so `:rule` validates against protocol capabilities
  inline instead of deferring failure to `:go`.
- Extend `scripts/check-cli-deps.sh` so no file in `apps/gomo-cli/tui/` (other than `main.cpp`)
  includes `wiring/`.
- Inject file read/write callbacks into `tui::Shell` so `save`/`load` can be unit-tested without
  filesystem I/O.

## Don't
- Do not add GTP or KataGomo wiring yet (`CLI-19`).
- Do not change TUI layout or rendering (`CLI-20`, `CLI-21`).

## Traps
- Check `cli08_*` tests that assert `"YXANALZ unsupported"` and coordinate any acceptance check
  update in `docs/features.json` with the owner.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-18`.

## Evidence
2026-11-29:
- Replaced `"YXANALZ unsupported"` with `"analysis unsupported"` (`core/view_models.cpp`) and
  `"analysis unsupported by the engine"` (`core/session.cpp`); updated pre-approved `cli08`
  assertions in `tests/cli/analysis_test.cpp`.
- Added `ProtocolCommands::supports(const Rules&)` (default `true`, overridden in `GomocupProtocol`
  via `encode::gomocupRuleId`) and checked it inline in `Session::boardAction()`; updated
  `cli05_refuse` to assert inline refusal on `:rule`.
- Extended `scripts/check-cli-deps.sh` rule 4 so no `apps/gomo-cli/tui/*` file except `main.cpp`
  may include `wiring/`.
- Added `tui::FileIo` injected read/write hooks to `tui::Shell` (defaulting to `ifstream`/`ofstream`).
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli18_'`: 3/3 passed.
  - `ctest --preset default --output-on-failure`: 227/227 passed (7 live tests skipped).
  - `cmake --build --preset tsan && ctest --preset tsan --no-tests=error --output-on-failure -R '^cli18_'`: 3/3 passed.
  - `scripts/check-core-deps.sh`, `scripts/check-cli-deps.sh`, `scripts/check-format.sh`,
    `scripts/check-line-length.sh`, `scripts/check-doc-comments.sh`,
    `scripts/check-ctest-coverage.sh build/default`, `node scripts/harness/harness-check.mjs`: all passed.

## Links
`features/gomo-cli-v2/planning.md`, `docs/design/gomo-cli.md`
