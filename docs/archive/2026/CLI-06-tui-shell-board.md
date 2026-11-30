---
id: CLI-06-tui-shell-board
type: todo
size: M
status: archived
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# TUI shell, focus, board panel and move list

## Scope
FTXUI app loop with panel layout and Tab/Shift-Tab focus (focused panel highlighted); board panel with cursor (arrows, hjkl), Enter to play, labels, blocked/torus drawing, last-move / best-move / numbered PV overlay; move list panel with ply selection. Snapshot tests render view-models to an FTXUI string screen.

## Don't
No console, command line or analysis panel yet.

## Traps
Render from view-models only; key handlers emit Actions. Drain the event queue on wake before rendering.

## Done-when
Features `CLI-06-*` in `docs/features.json` (`harness-track CLI-06`).

## Evidence
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher. New core
`ui_state` (Panel, focus order, BoardCursor), BoardView overlay fields, `Session::jumpTo` and
`shownPv`; new static lib `gomo_cli_tui` (`tui/panels`, `tui/shell`); `main.cpp` runs the app.
ctest `cli06_focus|cursor|selection|overlay|pv|jump|board|marks|frame|movelist|keys`: 11/11
passed (18 cases, cell-by-cell snapshots). Full suite 170/170; checks green.

Manual (dispatcher, through `script` with timed keys):
`build/default/apps/gomo-cli/gomo-cli --engine ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi`
(the `../Lab` path in the feature is relative to `Personal/`; from the repo it is `../../Lab`).
Placed h8, i8, i9 with the cursor, undo/redo/undo showed the undone tail, Tab to the move list,
selected ply 1 and Enter jumped the board to h8 only. `q` exit 0, no Rapfi process left. The
subagent also ran `g` (best move `*` shown) and `p` on Rapfi V2.

Decisions the planning did not settle: `Session::jumpTo` instead of a Jump Action; the shown PV
is the last non-empty PV of the request, only while the game is at the searched position; ASCII
glyphs (`X`, `O`, `#`, `@`, `[X]` last move, `*` best, PV numbers); keys `u`, `r`, `g` added
before the command line exists; `ForceHandleCtrlC(false)` so Ctrl-C closes the engine (exit 0).
CLI-07 must route typed characters to the command line before the global `q/u/r/g/s` keys.

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
