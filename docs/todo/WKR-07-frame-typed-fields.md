---
id: WKR-07-frame-typed-fields
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [frame-typed-fields, ADR-11-frame-typed-fields]
planning: frame-typed-fields
---
# Typed field captures in profile frames

## Scope
Add `field <name> regex=... type=...` to the profile `frame` syntax and join the typed values to `open`/`lines`/`close` in `map`. Ship the Rapfi V3 detail-block frame (`INFO PV n` to `INFO PV DONE`) so one block gives one `InfoEvent` (depth, nodes, score, elapsed, best line, a candidate with `rank = index + 1` and `winrate`, `pvCount` from `NUMPV`). Test on the gomoku-vn fixtures.

## Don't
No iteration or aggregation rule (`library-use-case-layer`). No new `SearchEvent` alternative.

## Traps
Depends on WKR-05 and WKR-06. The win-rate scale comes from the profile.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-11-frame-typed-fields](../adr/ADR-11-frame-typed-fields.md)
