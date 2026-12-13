---
id: WKR-18-json-search-flags
type: todo
size: M
status: done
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
2026-12-14. Both checks passed with `ctest --preset default -R 'wkr18_' --no-tests=error --output-on-failure`.
The tests cover both request fields, defaults across searches, C API commands and rejection
without writes. The five WKR-12 and WKR-13 groups passed. Rebuilt the wasm preset and ran
`node tests/wasm/replay_fixtures.mjs` with object and string limits and all four fixtures.
See AUD-23 and [the schema](../design/json-search.md). WKR-17 owns distance enforcement.

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
