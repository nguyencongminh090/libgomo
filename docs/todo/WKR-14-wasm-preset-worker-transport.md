---
id: WKR-14-wasm-preset-worker-transport
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings, ADR-12-json-c-api-and-worker-transport]
planning: language-bindings
---
# Emscripten preset and Worker transport

## Scope
Add a CMake preset that builds `gomo.wasm` and its JS glue, and the JS Worker transport (joins a unit with `\n`, one `sendCommand` per unit, buffers printed lines and feeds them after the call, `terminate()` on the single-thread build). Replay the gomoku-vn golden fixtures through it.

## Don't
No npm tarball yet. No Python.

## Traps
Depends on WKR-13. Exceptions: the profile layer needs them or a change first (ADR-12).

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-12-json-c-api-and-worker-transport](../adr/ADR-12-json-c-api-and-worker-transport.md)
