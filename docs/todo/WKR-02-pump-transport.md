---
id: WKR-02-pump-transport
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [single-thread-event-model, ADR-06-single-thread-pump-and-scheduler]
planning: single-thread-event-model
---
# PumpTransport helper for single-thread hosts

## Scope
Add `PumpTransport` (`feed(line)`, `pump()`, write callback). It never calls the listener inside `writeLine`; output is queued and delivered on `pump()`. Document the rule that a sink may call `startSearch`/`execute` from a callback and test it with a sink that does.

## Don't
No adapter change. No thread created in this target.

## Traps
The reentrancy case that deadlocks today (`writeMutex_`, `flushQueued`) must be a test.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
