---
id: TRANS-02-deadline-blocked-write
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [ADR-06-single-thread-pump-and-scheduler]
planning: 
---
# The deadline fires when a stdin write is blocked

## Scope
Fix review finding 2: `DeadlineEngine`'s watchdog calls `stop()` through the same write mutex the blocked search holds, so a full stdin pipe (or a 2 MiB line) stalls the deadline. Reproduce with `/bin/sleep 2` as a child that does not read; make the deadline end the search with a terminal event (e.g. close the transport or write without holding the lock `stop()` needs); regression test for a full pipe and a 2 MiB line; fix-log entry.

## Don't
No `Scheduler` yet (WKR-01). Do not change the default encoder.

## Traps
Closing the transport frees the write (review evidence); check what the engine reports afterwards.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
Fix: deadline `stop()` runs on a stopper thread in DeadlineEngine; fix-log `docs/fix-log/TRANS-02-deadline-blocked-write.md`; regression `trans02_full_pipe`. Clean worktree at c7790f3: default suite 360 entries, 0 failed (7 live skipped); core-deps, format, harness checks OK.

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
