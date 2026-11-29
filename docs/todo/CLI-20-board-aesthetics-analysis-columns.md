---
id: CLI-20-board-aesthetics-analysis-columns
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2]
planning: gomo-cli-v2
---
# Board aesthetics and analysis table readability

## Scope
- Add `BoardTheme` (`Ascii`, `Unicode`) to board rendering: `renderBoard()` defaults to `Ascii` so
  existing unit tests remain unchanged; `gomo-cli` defaults to `Unicode` (`●`/`○`/hoshi) with
  `--ascii` fallback.
- Add star points (hoshi) on standard 15x15 and 19x19 boards and distinct stone/score coloring
  (positive/negative/mate scores).
- Auto-hide empty `visits`, `win`, and `draw` columns in the analysis table when every row is `-`,
  giving PV more width.

## Don't
- Do not change the three-column panel layout or focus order (`CLI-21`).

## Traps
- Unicode stone glyphs (`●`/`○`) have display width 1 in most terminals; keep 3-column cell spacing
  aligned with column labels and two-digit PV numbers.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-20`.

## Evidence
2026-11-29:
- Added `--ascii` flag to `core/cli_args.{hpp,cpp}` and `BoardTheme { Ascii, Unicode }` to
  `tui/panels.{hpp,cpp}`. `renderBoard()` and `renderBoardPanel()` keep `BoardTheme::Ascii` as
  their default argument; `gomo-cli` (`tui/main.cpp`) defaults `Shell` to `BoardTheme::Unicode`
  unless `--ascii` is passed.
- Added Unicode stones (`●` Cyan bold, `○` White, Yellow last-move highlight), middle-dot grid
  (`·`), and hoshi (`+`) on 15x15 (5 points) and 19x19 (9 points) boards with 3-column alignment.
- Added positive/negative/mate score coloring (`+M` green bold, `-M` red bold, `+` green, `-` red)
  and optional `autoHideEmpty` column collapsing (`visits`, `win`, `draw`) in `renderAnalysis()`
  (enabled in `Shell::render()`, defaulted `false` on direct calls so `cli08_panel` stays intact).
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli20_'`: 4/4 passed.
  - `ctest --preset default --output-on-failure`: 235/235 passed (7 live skipped).
  - All dep, format, line-length, doc-comment, ctest-coverage, and harness checks passed.

## Links
`features/gomo-cli-v2/planning.md`, `apps/gomo-cli/tui/panels.cpp`
