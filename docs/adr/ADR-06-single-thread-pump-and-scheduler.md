---
id: ADR-06-single-thread-pump-and-scheduler
type: adr
size: L
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [single-thread-event-model, language-bindings, transport-block-write, engine-capabilities-options, ADR-01-info-event-candidates]
---
# The host pumps engine output and a Scheduler owns the deadline
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
gomoku-vn runs libgomo and Rapfi in one Web Worker. `TransportListener::onLine` must come from a
reader thread today: a transport that answers inside `writeLine` makes a sink that calls
`startSearch` wait for `writeMutex_` it already holds. `DeadlineEngine` owns a `std::thread`
watchdog and calls `stop()` under the write lock, so a blocked write stalls it. On Rapfi's
single-thread WASM build `sendCommand` runs the whole search before returning: no timer in the same
Worker can fire and YXSTOP is not heard. Planning `features/single-thread-event-model/planning.md`
was approved by the owner on 2026-12-02.

## Decision
1. **Pump contract on the transport (option A).** A single-thread transport never calls the listener
   from inside `writeLine`. It queues what the engine printed and delivers it on the host's next
   `pump()`. A new helper `PumpTransport` offers `feed(line)`, `pump()` and a write callback. A sink
   may call `startSearch` or `execute` from a callback. No adapter change.
2. **`Scheduler` interface (option D).** `schedule(delay, fn) -> id`, `cancel(id)`, `now()`,
   injected into `DeadlineEngine`. `ThreadScheduler` keeps today's behaviour, the Worker supplies one
   over `setTimeout`, `ManualScheduler` makes tests deterministic. The state machine in
   `deadline_engine.cpp` stays, minus its thread.
3. **Best-effort deadline.** On a build that cannot stop and blocks the host, `DeadlineEngine`
   cannot fire. The library says so through the `enforceableDeadline` capability
   (ADR-08), it does not promise it. The soft deadline is turnTime plus one stop; the server holds
   the hard deadline, so there are no `grace` semantics in the Worker.
4. **Target split.** Thread-using code (`gomo_transport` stream/process, blocking helpers,
   `ThreadScheduler`) is separated from thread-free code, so a WASM build links no `Threads`.
   `blocking_search` is not part of the WASM build.
5. **`QueuedSink` + `drain()` (option F) is later work** for threaded hosts; pump mode already
   delivers on the host thread.
6. **Order.** The blocked-write findings of the 2026-12-02 review are fixed first, each in its own
   todo, before the scheduler replaces the watchdog.

## Consequences
- New public types `PumpTransport` and `Scheduler`; `DeadlineEngine` takes a `Scheduler` (defaulted
  to `ThreadScheduler`, so existing callers compile unchanged).
- Core stays free of I/O and threads (`scripts/check-core-deps.sh`).
- A timer callback has the same blocked-write weakness as the watchdog; the scheduler is built on
  the fixed write path, not around it.
- Options B (re-entrant adapters), C (lock policy) and E (`tick(now)`) are rejected; revisit only
  with a new ADR.
