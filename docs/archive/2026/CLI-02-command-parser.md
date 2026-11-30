---
id: CLI-02-command-parser
type: todo
size: M
status: archived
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
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher. New core modules
`coord_notation`, `tokenizer` (public, for CLI-09's extension file), `command_parser`,
`cli_args`. ctest `cli02_coord`, `cli02_token`, `cli02_parser`, `cli02_complete`, `cli02_args`:
5/5 passed with `--no-tests=error`. Full suite 125/126 on the first run: `dead1_callback` failed
once under parallel load and passed 26 reruns (timing test, not touched here). All style, deps,
coverage and harness checks green.

Decisions the planning did not settle: Actions keep coordinates unresolved (`CoordSpec`; CLI-03
resolves with the board height). Error columns are 1-based bytes. `Go::timeGiven` false means
use `--time`; `time=0` and `match=0` mean no limit. `cmd` args stay text (session converts).
`ext` values typed by `inferValue` (`h8` stays a string). `rule` leaves opening and maxmoves
optional. `--rule` takes one value in the `rule` grammar. `--grace` empty = DeadlineEngine
default. `--cwd` default = text before the last `/` of the engine path; a bare name inherits.
Found outside scope: a relative `--engine` path breaks with the default `--cwd`, recorded as
CLI-12.

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
