---
id: WKR-09-option-schema
type: todo
size: M
status: backlog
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
Features are added to `docs/features.json` by the owner when this todo becomes active.

## Evidence

## Links
[ADR-08-engine-capabilities-and-options](../adr/ADR-08-engine-capabilities-and-options.md)
