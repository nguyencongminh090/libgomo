---
id: CLI-09-extension-file
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Extension file: developer commands, parse rules and rule/layout keys

## Scope
Planning section 'Extension file (F8)': the line format and validation in core (table-driven doctest, malformed lines with file:line errors); wiring turns definitions into Command, a regex LineParser chained before parseGomocupLine, and encoder `INFO key value` lines for Rules/BoardLayout extensions. `ext rule|layout|clear` commands; user commands get completion. Sample `apps/gomo-cli/examples/rapfi.ext` run against Rapfi V2.

## Don't
No compiled or dynamic plugins.

## Traps
A parse rule may only produce non-terminal CustomEvents; reject a regex matching a move line like 7,7.

## Done-when
Features `CLI-09-*` in `docs/features.json` (`harness-track CLI-09`).

## Evidence

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
