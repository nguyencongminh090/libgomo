---
id: WKR-01-scheduler-interface
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [single-thread-event-model, ADR-06-single-thread-pump-and-scheduler]
planning: single-thread-event-model
---
# Scheduler interface under DeadlineEngine

## Scope
Add `Scheduler` (`schedule(delay, fn) -> id`, `cancel(id)`, `now()`), `ThreadScheduler` (today's watchdog behaviour) and `ManualScheduler` (tests). `DeadlineEngine` takes a `Scheduler`, defaulted to `ThreadScheduler`. Deadline tests become deterministic with `ManualScheduler`.

## Don't
Do not change what ends a search (ADR-01). No Emscripten work.

## Traps
Depends on TRANS-02: do not rebuild the blocked-write weakness into the timer callback.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
