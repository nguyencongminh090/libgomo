---
id: WKR-03-thread-free-targets
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [single-thread-event-model, ADR-06-single-thread-pump-and-scheduler]
planning: single-thread-event-model
---
# Split thread-using code from thread-free targets

## Scope
Move stream/process transports, blocking helpers and `ThreadScheduler` out of the targets a WASM build links, so core, parse, profile, adapters, `PumpTransport` and `Scheduler` link no `Threads`. Add a dependency check next to `scripts/check-core-deps.sh`.

## Don't
No public header renames beyond what the split needs; keep the install/export names working (DIST-01).

## Traps
Depends on WKR-01 and WKR-02. Check the install export set.

## Done-when
Features are added to `docs/features.json` by the owner when this todo becomes active.

## Evidence

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
