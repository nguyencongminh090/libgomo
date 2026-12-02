---
id: WKR-12-json-layer
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings, ADR-12-json-c-api-and-worker-transport]
planning: language-bindings
---
# gomo_json writer and reader

## Scope
Add the `gomo_json` target: a hand-written writer and a small reader, the event/result schema with `schemaVersion`, round-trip tests, and a measured size at `-Oz` against the +0.5 MB budget.

## Don't
No third-party JSON library. No C API yet.

## Traps
Exceptions: check what the reader needs; the profile layer still uses `try`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-12-json-c-api-and-worker-transport](../adr/ADR-12-json-c-api-and-worker-transport.md)
