---
id: WKR-21-wasm-size
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request]
planning: rapfi-search-flags
---
# Reduce the wasm bundle size

## Scope
Measure and cut gomo.wasm + glue + transport (574,506 B raw) toward 50 KB less; record the options tried in a note (`docs/notes/`).

## Don't
No behaviour change; no feature removal without the owner.

## Traps
Size flags (`-Oz -flto`) are already used (`docs/notes/2026-12-03-wasm-size.md`).

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-21"`); `harness-track WKR-21` lists them.

## Evidence

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
