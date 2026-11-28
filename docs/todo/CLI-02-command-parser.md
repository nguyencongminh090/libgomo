---
id: CLI-02-command-parser
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Pure command parser, coordinate notation and argument parser

## Scope
In `gomo_cli_core`: coordinate notation (`h8` with letters including `i`, row 1 at the bottom, `aa`.. past 26 columns; `x,y` 0-based) both ways; the command parser (text -> Action variant or ParseError with column) for every planning F5 command, plus `ext` and `play best`; `cli_args` (argv -> Config with ProcessOptions fields, `--cwd` default = engine directory, `--time` default 5000 ms, `--ext`, `--grace`, `--board`, `--rule`). Command-name completion. Table-driven doctest including malformed input.

## Don't
No engine calls, no session state, no TUI.

## Traps
`go time=0` means no limit (empty turnTime), not 0 ms. Board-size bounds come from Position::kMaxSide. Coordinates are validated against the board later (game), not by the parser.

## Done-when
Features `CLI-02-*` in `docs/features.json` (`harness-track CLI-02`).

## Evidence

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
