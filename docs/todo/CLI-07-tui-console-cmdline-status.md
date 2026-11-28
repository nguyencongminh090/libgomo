---
id: CLI-07-tui-console-cmdline-status
type: todo
size: M
status: backlog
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

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
