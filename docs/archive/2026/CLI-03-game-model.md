---
id: CLI-03-game-model
type: todo
size: M
status: archived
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
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher. New core modules
`game` (Game, GameError, LoadError) and `view_models` (BoardView, MoveListView). ctest
`cli03_undo|jump|layout|rules|new|bounds|save|load|view`: 9/9 passed with `--no-tests=error`
(24 cases, 459 assertions). Full suite 135/135; style, deps, coverage and harness checks green.

Decisions the planning did not settle: save returns a string and load takes one (file I/O left
to a later layer). Script order: header, `new`, full `rule`, `layout` torus/block/portal,
`ext`, `play` for the whole record, then one `undo` per move past the cursor. Load whitelist:
play, undo, redo, new, rule, layout, ext (undo/redo added so the cursor survives). Load starts
from the default game and keeps Limits (never saved). `rule` resets an omitted opening and
maxmoves. `new` keeps rules and layout, refused if the layout does not fit. `layout block` and
`layout portal` toggle. A layout change replays the redo tail too. `Position::play` does reject
a blocked cell (`PositionError::Blocked`).

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
