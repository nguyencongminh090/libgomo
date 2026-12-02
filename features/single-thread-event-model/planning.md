---
id: single-thread-event-model
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: [language-bindings, engine-search-deadline, transport-block-write, engine-capabilities-options]
---
# Single-thread (pump) event model, timer-based deadline, events on the caller's thread

Size L: changes the Transport/adapter threading contract and `DeadlineEngine`.

## Goal
- A documented single-thread mode: the host pushes lines into the adapter (WASM in a Worker, game
  loops, JS event loops) and no library code creates a thread.
- A deadline that runs on a host timer, not on `DeadlineEngine`'s own `std::thread`.
- A way to deliver events on the caller's thread (gomo-cli built `EventQueue` for this).
- Core, parse, adapters and the new deadline build for Emscripten without pthreads (spike
  `docs/notes/2026-12-02-spike-wasm-size.md`: core, parse and the Gomocup adapter already do).

Driver: gomoku-vn runs libgomo and Rapfi in one Worker. Rapfi's `sendCommand` may print its reply
before it returns. The server stays authoritative for deadlines; the Worker needs a soft deadline
(STOP on the multi-thread build, terminate and respawn on the single-thread one).

## Build facts (gomoku-vn, rapfi-6d, 2026-12-02)
- Single-thread Rapfi WASM (`wasm-web-single-release`): `sendCommand` runs the whole search
  before it returns. YXSTOP is not heard, and a `setTimeout` in the same Worker cannot fire until
  the search returns. A Worker `Scheduler` therefore cannot enforce a deadline on this build; the
  limits must go to the engine (`INFO timeout_turn`, `max_depth`, `timeout_match`) and the hard
  stop is terminate and respawn by the application.
- Multi-thread build: the search runs on pthreads, `sendCommand` returns early, a timer and YXSTOP
  work.
- The printed lines of a single-thread search arrive during `sendCommand`; the Worker glue buffers
  them and feeds them after the call returns, so on that build every event of a search arrives in
  one burst at its end. Progress is not live there.

## Non-goals
Shipping the WASM build and C API (see `language-bindings`). Respawn policy (the application's).
Changing what ends a search (ADR-01) or the GOMO-04 ERROR rule.

## Constraints
- Today `TransportListener::onLine` must come from a reader thread. `GomocupEngine::startSearch`
  writes under `writeMutex_`; a transport that answers inside `writeLine` calls `onLine` on the
  same thread, and a sink that calls `startSearch` or `execute` from that callback then waits for
  `writeMutex_` it already holds. `flushQueued` takes `writeMutex_` on the reader thread too.
- `DeadlineEngine` calls `inner_.stop()` from its watchdog; `stop()` takes the write lock, so a
  blocked write stalls the deadline (review 2026-12-02, `docs/reports/repo-quality-2026-12-02.md`).
  A timer callback has the same weakness; do not rebuild it unseen.
- `gomo_transport` and `gomo_engine` require `Threads`; `blocking_search` is blocking by design.
- Core stays free of I/O and threads (`scripts/check-core-deps.sh`).

## Options
Delivery of host input:
- **A. Contract on the transport.** A pump transport never calls the listener from inside
  `writeLine`; it queues what the engine printed and delivers it on the next `pump()` the host
  makes from its own event loop. No adapter change. Needs one helper, `PumpTransport`
  (`feed(line)` for the host, `pump()` to drain, a write callback for output), and a written
  rule that a sink may call `startSearch` from a callback.
- **B. Re-entrant adapters.** Replace `writeMutex_` with a re-entrancy-safe scheme (defer writes
  made from a callback until the current one returns). Works with any transport; larger change in
  three adapters and harder to prove.
- **C. Policy-free adapters.** A lock policy template (real mutex, or none). Compile-time split;
  doubles the test matrix.

Deadline:
- **D. `Scheduler` interface** (`schedule(delay, fn) -> id`, `cancel(id)`, `now()`), injected into
  `DeadlineEngine`. `ThreadScheduler` keeps today's behaviour; the Worker supplies one over
  `setTimeout`; `ManualScheduler` makes tests deterministic. The state machine in
  `deadline_engine.cpp` stays, minus its thread.
- **E. Host-driven `tick(now)`.** Simpler, but every host needs a loop that calls it.

Events on the caller's thread: **F.** move `EventQueue` into the library as an optional sink
decorator (`QueuedSink` + `drain()`); pump mode already delivers on the host thread, so this is
for threaded hosts only.

Targets: split thread-using code (`gomo_transport` stream/process, blocking helpers,
`ThreadScheduler`) from thread-free code so a WASM build links no `Threads`.

## Decision
Proposed, not decided: **A + D (+ F later)**, with the target split. The deadline stays
best-effort: on a build that cannot stop and blocks the host, `DeadlineEngine` cannot fire, and the
library says so through a capability (`engine-capabilities-options`) instead of promising it. A keeps the adapters' locking
proven by tsan; D reuses the current deadline logic. Each of B, C, E remains open if the owner
prefers it.

## Open questions
Answered by gomoku-vn (2026-12-02): a transport may be required never to call the listener inside
`writeLine` (option A); `blocking_search` is not needed in WASM.

- Does the soft deadline in the Worker also need `grace` semantics, or only turnTime plus one
  stop (the server holds the hard deadline)?
- Do the blocked-write findings of the 2026-12-02 review get fixed first, in their own todos?
