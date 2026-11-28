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

Owner decision 2026-11-28 (changes F5 and the CLI-02 grammar): `analyze <coord> [<coord>...]`
analyzes exactly the cells given; `analyze` with no coordinate is a parse error. The session
sends only those cells (no automatic candidate list). The YXANALZ predicate ends on a terminal
event, on `ERROR No valid analyze move`, on V3's `Unknown command` reply, or on cancel + nudge;
V2's per-entry `ERROR ... ignored.` lines do not end it. Existing tests that use a bare
`analyze` (cli02 parser table, cli05 session cases) are updated to the new grammar on the
owner's instruction.

## Don't
No extension file yet.

## Traps
nps = nodes / elapsed, guard elapsed 0. YXANALZ on V2 may answer only ERROR: show 'unsupported', not a hang.

## Done-when
Features `CLI-08-*` in `docs/features.json` (`harness-track CLI-08`).

## Evidence

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
