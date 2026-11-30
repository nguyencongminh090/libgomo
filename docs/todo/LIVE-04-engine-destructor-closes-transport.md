---
id: LIVE-04-engine-destructor-closes-transport
type: todo
size: M
status: done
owner: claude
created: 2026-12-01
supersedes: []
links: [LIVE-02-ext09-live-abort-on-failure]
planning: 
---
# Engine destructors close their transport

## Scope
The library contracts "the listener outlives the transport" (`Transport::start`) and "the
transport outlives the engine" (`GomocupEngine`, `GtpEngine`, `KataGomoEngine`) only hold
together if the transport is closed before the engine dies (LIVE-02, `docs/handoff.md`
Uncertain). Owner decision 2026-12-01: option B+A.
- B: `~GomocupEngine`, `~GtpEngine` and `~KataGomoEngine` call `transport_.close()`, so the
  natural declaration order (transport, then engine) is safe on any exit, including a throw.
- A: their `///` docs say so, and what still holds: the transport outlives the engine; sinks
  outlive the engine (the destructor may deliver the final "engine connection closed" event);
  do not destroy the engine while holding a lock a sink callback takes (`close()` joins the
  reader thread).
- An audit (`docs/audit/AUD-13-...`) records the decision and the rejected options (C: detach a
  listener from `Transport`; D: engine owns the transport; both size L).

## Don't
- Do not change the `Transport` interface or any transport implementation.
- Do not remove `test::CloseOnUnwind` or edit the LIVE-02 tests; the new test is separate.
- Do not change engine ownership (the transport stays borrowed).

## Traps
- `close()` delivers `onClosed` synchronously into the engine being destroyed: it must run in
  the destructor body, while members (mutex, sinks, queued command) are still alive. The
  engines are `final`, so the virtual call reaches the right override.
- `RawLogTransport::close()` forwards to the inner transport; its `onClosed` pushes to the CLI
  queue, which already must outlive it. Check the CLI session tears down in that order.
- `ProcessTransport::close()` joins the reader; a destructor running on the reader thread
  (engine destroyed from a sink callback) must not self-join (it already guards this).

## Done-when
Features in `docs/features.json` with `"todo": "LIVE-04"` (written by Claude on the owner's
"Approve B+A") all pass.

## Evidence
Owner approved the features 2026-12-01 ("approve").
Change: `~GomocupEngine`, `~GtpEngine`, `~KataGomoEngine` call `transport_.close()` when
open() succeeded (`opened_`); class comments state the rule (A); AUD-13 records the decision.
Test: `tests/live/engine_destructor_test.cpp`, ctest `live04_{gomocup,gtp,katagomo,unopened}`
(fake_gomocup --silent; GTP and KataGomo use an encoder of lines the fake ignores, so each
search is still running when the scope is left by a throw; the sink gets
"engine connection closed"). `live04_unopened`: an engine never opened leaves the transport
startable by a second engine.
Red: with the gomocup close replaced by `(void)opened_`, `live04_gomocup` aborts with
"pure virtual method called" (SIGABRT). Green with it.
Results 2026-12-01: `ctest --preset default` 358/358 (7 live skipped, build_release included);
`ctest --preset tsan` 358/358; check-core-deps, check-format, harness-check OK.
The CLI session teardown is covered by the default and tsan cli suites (unchanged, passing).

## Links
`include/gomo/gomocup/gomocup_engine.hpp`, `include/gomo/gtp/gtp_engine.hpp`,
`include/gomo/katagomo/katagomo_engine.hpp`, `include/gomo/transport/transport.hpp`,
`tests/support/close_on_unwind.hpp`, `docs/fix-log.md` (LIVE-02)
