---
id: WKR-06-info-event-side-to-move-field
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [info-event-side-to-move, ADR-10-info-event-side-to-move]
planning: info-event-side-to-move
---
# InfoEvent sideToMove, pvCount and blackView

## Scope
Append `std::optional<Side> sideToMove` and `std::optional<int> pvCount` to `InfoEvent`; the adapters stamp `sideToMove` in `deliver` from the search position; add `blackView(score, side)` and a win-rate perspective declared in the profile.

## Don't
Parsers stay pure and take no position. Do not normalise stored scores.

## Traps
Append at the end so aggregate initialisation and `==` keep working; check the CLI and fixtures that build `InfoEvent`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-10-info-event-side-to-move](../adr/ADR-10-info-event-side-to-move.md)
