---
id: WKR-05-score-mate-unknown
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [info-event-side-to-move, ADR-10-info-event-side-to-move]
planning: info-event-side-to-move
---
# Score kinds MateUnknown and MatedUnknown

## Scope
Add `Score::Kind::MateUnknown` and `MatedUnknown`; the Gomocup parser maps `ev +M*` / `-M*` to them. Update every `switch` over `Score::Kind` (CLI view models) and the JSON/text renderers.

## Don't
No other parser change. No new `SearchEvent` alternative.

## Traps
Warnings-as-errors will list the switches; `value` is unused for the new kinds.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-10-info-event-side-to-move](../adr/ADR-10-info-event-side-to-move.md)
