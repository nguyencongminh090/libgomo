---
id: CLI-08-analysis-panel-yxanalz
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Analysis panel, multi-PV table, PV preview and YXANALZ

## Scope
Analysis panel: depth, nodes, nps, score kinds, multi-PV candidate table; selecting a row previews its PV on the board. `analyze` as Until (ends on terminal, ERROR message, or cancel + nudge). `stop`, force over a search. Live run against Rapfi V2 recorded in `docs/reports/`.

## Don't
No extension file yet.

## Traps
nps = nodes / elapsed, guard elapsed 0. YXANALZ on V2 may answer only ERROR: show 'unsupported', not a hang.

## Done-when
Features `CLI-08-*` in `docs/features.json` (`harness-track CLI-08`).

## Evidence

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
