---
id: WKR-18-json-search-flags
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request]
planning: rapfi-search-flags
---
# multiPv and minSecondMoveDistance in the JSON API

## Scope
Add both fields as optional members of the `startSearch` JSON position/limits object in `src/json/schema.cpp`, with validation (ints, `multiPv` >= 1, distance >= 0) and the C API / `worker_transport.mjs` pass-through. Update the schema doc. Schema stays v1.

## Don't
No version bump. No profile change.

## Traps
Absent fields must give today's behaviour exactly.

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-18"`); `harness-track WKR-18` lists them.

## Evidence

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
