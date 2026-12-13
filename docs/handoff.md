---
id: handoff
type: handoff
size: S
status: active
owner: codex
created: 2026-11-30
supersedes: []
links: [WKR-18-json-search-flags, AUD-23-json-search-flags, WKR-17-second-move-distance]
---
# Handoff

## Doing now
2026-12-14. WKR-18 is done. Both acceptance checks, JSON and C regression groups and
the rebuilt Wasm Worker replay passed. See AUD-23 and [JSON search](design/json-search.md).

## Next step
WKR-17 can use the existing SearchRequest::minSecondMoveDistance field. Implement the
profile conditions and commands there. The C handle already forwards both flags.

## Uncertain
Rapfi V3 still uses BOARD or BEGIN before YXNBEST. Verify the live non-empty board
sequence when updating the profile. The Worker tests exercise command emission only.

## Blockers
None for WKR-18.
