---
id: WKR-02-pump-transport
type: todo
size: M
status: done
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
- Added `PumpTransport` (`include/gomo/transport/pump_transport.hpp`, `src/transport/pump_transport.cpp`, in `gomo_transport` until WKR-03 splits the targets): `feed`, `feedClosed`, `pump`, write callback; no thread, no lock. The listener runs only inside `pump()`; a reentrant `pump()` returns 0; `close()` reports `onClosed(Requested)` once.
- Tests `wkr02_order` and `wkr02_pump` (`tests/transport/wkr02_pump_test.cpp`): order, never inside `writeLine`, a sink that calls `startSearch` from a callback on a real `GomocupEngine` (no deadlock, thread count unchanged via `/proc/self/task`). Both pass; format and core-deps checks pass.
- `WKR-02-suite` passed 2026-12-02: full default ctest (no failures, 7 live skipped), check-core-deps, check-format, harness-check (0 errors).

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
