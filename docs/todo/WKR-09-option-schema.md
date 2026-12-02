---
id: WKR-09-option-schema
type: todo
size: M
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-capabilities-options, ADR-08-engine-capabilities-and-options]
planning: engine-capabilities-options
---
# OptionSchema and setOption from the profile

## Scope
Add the profile `option` head (name, type, range, default, setter template), `setOption(name, Value)` validated against it, `Busy` while a search runs, and the Limits-to-options table as profile data (`turnTime`, `matchTime`, `maxDepth`, `maxNodes`). PV count is a standard option.

## Don't
Do not add `multiPv` to `Limits`. Do not queue options silently.

## Traps
Depends on WKR-08. `defaultGomocupRequest` keeps working for profiles without the table.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

- `wkr09_option` passed. It checks loader validation and reads the Gomocup wire through
  `PumpTransport`, including Busy through `DeadlineEngine`, invalid values, no queued write,
  and recovery after a refused transport write.

## Links
[ADR-08-engine-capabilities-and-options](../adr/ADR-08-engine-capabilities-and-options.md)
