---
id: CLI-23-help-overlay-analysis-enter-mouse
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2, CLI-21-responsive-layout-panel-toggles-tab]
planning: gomo-cli-v2
---
# Help overlay, analysis Enter-to-play, and basic mouse support

## Scope
- Add `?` key and `:help` command to open/close an in-app help overlay listing keybindings,
  built-in commands, and loaded `--ext` commands.
- In the Analysis panel, pressing `Enter` on a selected candidate row plays that candidate move
  (when the report matches the current position).
- Add basic FTXUI mouse clicks: focus panel on click, move board cursor / play on click, select
  move-list or analysis row on click.

## Don't
- Do not break keyboard-only operation or existing keybinding tests.

## Traps
- Swallow all keys except `Esc`/`?`/`q` while the help overlay is open so global keys do not fire
  underneath.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-23`.

## Evidence
2026-11-29:
- Added `Help` action (`:help [command]`) to `core/command_parser.{hpp,cpp}` and `Handled::Shell`
  routing in `core/session.cpp`.
- Added `renderHelpOverlay()` (`tui/panels.{hpp,cpp}`) and `?` / `:help` toggle in `tui::Shell`
  composing via `ftxui::dbox` and swallowing all keys except `Esc`/`?`/`q`/`Ctrl-C` while open.
- Added `Enter` in `Shell::onAnalysisKey()` to play the selected analysis candidate move when
  `session_.analysisCurrent()` is true (refusing with an inline message otherwise).
- Added basic FTXUI left-click mouse support via `ftxui::reflect()` panel boxes in `tui::Shell`
  (focus panel, move/play board cell, select move-list ply, select analysis candidate row).
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli23_'`: 3/3 passed.
  - `ctest --preset default --output-on-failure`: 245/245 passed (7 live skipped).
  - All dep, format, line-length, doc-comment, ctest-coverage, and harness checks passed.

## Links
`features/gomo-cli-v2/planning.md`, `apps/gomo-cli/tui/shell.cpp`
