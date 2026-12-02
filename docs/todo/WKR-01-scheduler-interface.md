---
id: WKR-01-scheduler-interface
type: todo
size: M
status: done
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
2026-12-02: `Scheduler`, `ThreadScheduler` (one timer thread, each task on its own thread so a task blocked in `stop()` cannot hold back the timeout timer, TRANS-02) and header-only `ManualScheduler`; `DeadlineEngine` lost its watchdog and stopper threads and takes an optional `Scheduler&` (default: an owned `ThreadScheduler`). `wkr01_scheduler` (6 cases, no real time for the deadline ones) and every `dead*`/`trans02` test pass; full default suite 375/375 (7 live skipped), core-deps, format, doc-comments, line-length and harness checks OK. Known: `dead1_callback` (its sink sets `busy` after `++calls`, the test thread polls between) flakes more often: 17/400 now vs 2/400 before, likely because the timeout callback runs on a fresh thread. Test left unchanged; owner may reorder those two lines.

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
