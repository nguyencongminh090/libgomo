---
id: WKR-03-thread-free-targets
type: todo
size: M
status: done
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
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

- `scripts/check-thread-free-deps.sh` built and installed with `GOMO_ENABLE_THREADS=OFF`
  and CMake Threads lookup disabled. The source include and link checks passed, and the
  installed consumer received the scripted best move through `PumpTransport` and cancelled
  its deadline timer.
- `ctest --preset default -R 'dist01_install_consumer' --no-tests=error --output-on-failure`
  passed. The relocated native package exported the existing targets, linked the default
  `DeadlineEngine` constructor and stream and process transports, and delivered a first move.
- The default build and CTest suite passed with 368 tests passed and seven optional live
  tests skipped. The suite included the Release build with warnings as errors, style checks
  and the installed consumer. The core dependency, format and harness checks passed.
- The native `gomo_example_search` ran against Rapfi V2 and returned best move `7,6`.

## Links
[ADR-06-single-thread-pump-and-scheduler](../adr/ADR-06-single-thread-pump-and-scheduler.md)
[AUD-14-thread-free-targets](../audit/AUD-14-thread-free-targets.md)
