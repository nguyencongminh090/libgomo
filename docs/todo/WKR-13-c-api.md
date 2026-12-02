---
id: WKR-13-c-api
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings, ADR-12-json-c-api-and-worker-transport]
planning: language-bindings
---
# Handle-based JSON C API

## Scope
Add the C API (`gomo_create`, `gomo_destroy`, `gomo_set_rules`, `gomo_set_options`, `gomo_start_search`, `gomo_feed_line`, `gomo_tick`, `gomo_stop`, `gomo_capabilities`, `gomo_set_sink`, `gomo_poll`, `gomo_free`) with a native test that drives a Gomocup fake through it.

## Don't
No struct ABI. Do not freeze before the gomoku-vn P3 replay.

## Traps
Depends on WKR-01 to WKR-12. Send the schema draft to gomoku-vn first.

## Done-when
Features are added to `docs/features.json` by the owner when this todo becomes active.

## Evidence

## Links
[ADR-12-json-c-api-and-worker-transport](../adr/ADR-12-json-c-api-and-worker-transport.md)
