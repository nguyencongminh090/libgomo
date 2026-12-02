---
id: TRANS-01-process-transport-close-callback-deadlock
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [ADR-06-single-thread-pump-and-scheduler]
planning: 
---
# Closing a ProcessTransport from another transport's onClosed callback deadlocks

## Scope
Fix review finding 1 (`docs/reports/repo-quality-2026-12-02.md`): `ProcessTransport::close` holds a static mutex while it joins the reader thread, and the `onClosed` callback of the outer transport needs the same mutex to close the inner one. Reproduce with two transports on `/bin/sleep 1`; add the regression test; write the fix-log entry.

## Don't
Do not change the `Transport` interface. Do not weaken the existing close/lifetime tests (LIVE-02, LIVE-04).

## Traps
Do not call the callback with the lock held; check the destructor path of the engines (LIVE-04).

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
Fix `joinMutex_` per instance; fix-log `docs/fix-log/TRANS-01-close-callback-deadlock.md`; default suite 359 entries, 0 failed; core-deps, format, harness checks OK.

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
