---
id: CLI-06-tui-shell-board
type: todo
size: M
status: backlog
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

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
