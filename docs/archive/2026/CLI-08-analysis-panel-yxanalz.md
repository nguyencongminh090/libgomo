---
id: CLI-08-analysis-panel-yxanalz
type: todo
size: M
status: archived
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
2026-11-28. Implemented by an Opus subagent (resumed once after a rate limit); checks re-run and
the predicate and test diffs read by the dispatcher. New core `analysis` (AnalysisReport, nps
guarded for elapsed 0), AnalysisView, `Panel::Analysis`, `ProtocolCommands::analysisEnd`; fake
engine modes `--analyze-check` and `--v3`. ctest `cli08_*` 16/16; full suite 199/199; tsan
`^cli0[458]_` 37/37 with no report; checks green. Live run recorded in
`docs/reports/gomo-cli-live-2026-11-28.md` (Rapfi V2 0.44.01 and V3 0.43.02).

Owner-authorised test edits: `command_parser_test.cpp` bare `analyze` row -> `analyze h8 7,7`,
plus a malformed row (bare `analyze` -> "missing coordinate"); `session_test.cpp` three
`r.act("analyze")` -> `r.act("analyze h8")`. No other existing test changed.

YXANALZ ends on a terminal event, exactly `ERROR No valid analyze move`, exactly
`ERROR Unknown command: YXANALZ` (V3), or cancel + nudge; per-entry errors do not end it.

Caveat on the live feature: Rapfi prints live depth/score/PV only after `YXSHOWINFO`, which the
app does not send; the live run sent it by hand (`:raw YXSHOWINFO`). Owner decision 2026-11-28:
never sent automatically; `rapfi.ext` offers it (CLI-09).
Other decisions: the Analysis panel is reached with `a` (not in the Tab cycle, which cli06/07
tests pin), sits under the console, previews a row's PV only while focused; `shownPv()` skips
reports with only lower-ranked candidates (no flicker); `Game::load` rejects engine/app words
even when their arguments do not parse; off-board cells are refused locally, occupied cells are
sent for the engine to report.

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
