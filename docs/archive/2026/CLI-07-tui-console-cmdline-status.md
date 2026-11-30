---
id: CLI-07-tui-console-cmdline-status
type: todo
size: M
status: archived
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Console panel, command line and status bar

## Scope
Console panel: >> and << lines coloured by event type, per-type filter toggles, pause-scroll, bounded history. Command line: `:` to focus, inline parse errors, history up/down, tab completion. Status bar: engine name (ABOUT), state, rules, side to move, last EngineError, key hints.

## Don't
No analysis table yet.

## Traps
A parse error must send nothing. Status must show Closed with CloseReason and exit status, and NoAnswer.

## Done-when
Features `CLI-07-*` in `docs/features.json` (`harness-track CLI-07`).

## Evidence
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher. New core
`console` (ConsoleLog: 10 000-row cap, filters, pause, scroll), ConsoleView and StatusView,
`CommandLine` (history, completion), `Session::identify()` and `engineName()`; tui console,
command line and status bar. ctest `cli07_console|filter|pause|bound|multiline|history|
complete|parse|route|status|about|save|layout`: 13/13 (21 cases). Full suite 183/183; checks
green. A parse error sends nothing (proven against the fake engine by the `>>` count).

Manual (dispatcher, `script` with timed keys, 170x40, Rapfi V2 via `../../Lab/...`):
`:raw ABOUT` showed `>> ABOUT` and `<< name="Rapfi", ...`; status `engine Rapfi 0.44.01: idle`;
`:foo` showed `unknown command 'foo' (column 1)`; `pkill -KILL -x pbrain-rapfi` showed
`closed (end of output), signal 9`; `:engine restart` went busy (ABOUT) then idle with the
engine name; `:quit` exit 0, no Rapfi left.

Decisions the planning did not settle: ABOUT is sent by an explicit `Session::identify()` after
start and restart (runs as Busy with an Until; `go` meanwhile is refused as busy); a successful
restart clears `lastError()`; engine name = `name` + first word of `version`; refused multi-line
writes split into rows, other control characters as `\xNN`; parse error keeps the text with a
caret row, no history entry; console filter keys `1`-`8`, Space pause. Known limit: an engine
that answers ABOUT with `UNKNOWN` or never stays Busy until `engine restart`.

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
