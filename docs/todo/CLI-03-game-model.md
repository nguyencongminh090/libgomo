---
id: CLI-03-game-model
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Game model: undo/redo by replay, move list, rules, layout, save/load

## Scope
In `gomo_cli_core`: Game holds size, BoardLayout, Rules, Limits defaults, the full move list and the cursor ply. undo/redo and move-list jump rebuild a Position by replaying a prefix of moves. `layout` and `new` rebuild with validation (PositionError, RulesError messages). save writes a CLI command script; load replays it with the board-command whitelist. View-models for board (stones, last move, blocked, torus) and move list.

## Don't
No engine, no TUI, no event queue.

## Traps
Position has no undo; `moves()` is invalidated by play(), copy before replay. Changing the layout after moves replays them and may fail on a blocked cell: report it, keep the old game.

## Done-when
Features `CLI-03-*` in `docs/features.json` (`harness-track CLI-03`).

## Evidence

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
