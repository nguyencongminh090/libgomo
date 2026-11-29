---
id: CLI-21-responsive-layout-panel-toggles-tab
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2, CLI-20-board-aesthetics-analysis-columns]
planning: gomo-cli-v2
---
# Responsive layout, panel toggles, status/footer split, and Tab cycle

## Scope
- Add collapsible Console and MoveList panel toggles so users can give more space to Board or
  Analysis.
- Add a narrow-terminal vertical fallback when terminal width cannot fit all three columns.
- Split status bar (with color-coded engine-state badges) and key hints onto a dedicated footer
  line.
- Add `Panel::Analysis` to `kShellPanelOrder` so `Tab` cycles `Board -> MoveList -> Console ->
  Analysis` (`a` stays a direct shortcut); update `cli07` Tab-order checks with owner approval.

## Don't
- Do not change `CommandLine` editing (`CLI-22`) or add mouse/help overlay (`CLI-23`).

## Traps
- If a toggled-off panel currently holds focus, move focus to the next visible panel.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-21`.

## Evidence
2026-11-29:
- Added `Panel::Analysis` to `kShellPanelOrder` (`Board -> MoveList -> Console -> Analysis`) and
  updated the two pre-approved `cli07` Tab-order checks in `tests/cli/console_test.cpp`.
- Added collapsible MoveList (`m`) and Console (`c`) panel toggles in `tui::Shell` with immediate
  focus handoff to the next visible panel when hiding the focused panel.
- Added narrow-terminal vertical fallback (`terminalWidth > 0 && terminalWidth < 96`) in
  `Shell::render(int terminalWidth)` wired to `screen.dimx()` in `tui/main.cpp`.
- Added color-coded state badges (`idle` green, `searching`/`analyzing` cyan bold,
  `busy`/`stopping`/`restarting` yellow, `down` red bold) in `renderStatusBar()` and a dedicated
  key-hints `renderFooter()` enabled in `tui/main.cpp` via `Shell::setSplitFooter(true)`.
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli21_'`: 4/4 passed.
  - `ctest --preset default --output-on-failure`: 239/239 passed (7 live skipped).
  - All dep, format, line-length, doc-comment, ctest-coverage, and harness checks passed.

## Links
`features/gomo-cli-v2/planning.md`, `apps/gomo-cli/tui/shell.cpp`
