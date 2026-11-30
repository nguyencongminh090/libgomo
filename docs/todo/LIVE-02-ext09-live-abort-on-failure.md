---
id: LIVE-02-ext09-live-abort-on-failure
type: todo
size: M
status: done
owner: claude
created: 2026-11-30
supersedes: []
links: [EXT-09-rect-boards, LIVE-01-force-live-test, DEAD-01-deadline-engine-decorator]
planning: 
---
# A failed ext09_live aborts with "pure virtual method called"

## Scope
`ext09_live` (`tests/live/rapfi_live_test.cpp:267`) against the dev Rapfi V3 binary
(`../../Lab/Rapfi_V3_PTR/dev/rapfi/build-release/pbrain-rapfi`) gets no answer on the 15x10
board, the `REQUIRE(sink.wait(10s))` fails, and the process then aborts with "pure virtual
method called" instead of reporting one failed case. Noted in `docs/handoff.md` (Uncertain).
Follow the bugfix chain: reproduce, find the root cause, add a regression check that stays,
write the fix-log entry. A failed REQUIRE in a live case must leave a normal doctest failure.

## Don't
- Do not make the dev binary answer on 15x10 or change what `ext09_live` asserts; why that
  binary does not answer (Rapfi side, or RECTSTART) is a separate question, note it as a new
  todo if it turns out to be ours.
- Do not weaken `ext09_live` or any other live case to hide the abort.

## Traps
- Unverified first guess: locals die in reverse order, so on a thrown REQUIRE `sink` (declared
  last) is destroyed while `guarded`/`engine` still hold it and the search is running; the
  DeadlineEngine watchdog or the reader thread then calls a method on a dead `Terminal`. If so,
  decide which layer owns the fix: the test (declare the sink first, close the transport on
  scope exit) or the library (the EventSink lifetime contract in `include/gomo/core/` and
  DeadlineEngine's destructor). A library change touching the public contract steps up in size.
- Other live cases (`gomo2_*`, `gomo7_live`, `ext10_live`) may share the same layout; check them.
- The regression check must not need a real Rapfi: a fake transport or `fake_gomocup` that never
  answers, so it runs in the default suite (and under tsan).

## Done-when
Acceptance lives in `docs/features.json`: `LIVE-02-*` features, added with the owner.

## Evidence
- Reproduced 2026-11-30: ext09_live with the dev build-release binary printed "pure virtual method
  called" and doctest reported `CRASHED: SIGABRT` after the line 289 REQUIRE.
- Root cause and fix: fix-log `LIVE-02-01-live-test-listener-dies-first` (test layer; no library
  change). The first guess in Traps was wrong (the watchdog is joined before its second deadline).
- `live02_abandon` was red (SIGABRT) before the guard and green after.
- All 12 live cases passed against V2 `Rapfi_V2/.../build/pbrain-rapfi` and V3
  `gomoku-portal-ui-distribute/pbrain-rapfi` (GOMO_RAPFI, _V2, _V3 set).
- Not done (out of scope): why the dev build-release binary does not answer on 15x10; and the
  two lifetime contracts (`Transport::start`, `GomocupEngine`) that only fit with "close before
  the engine dies" are not stated together in the library docs. Noted in the handoff.

## Links
`tests/live/rapfi_live_test.cpp`, `include/gomo/engine/deadline_engine.hpp`,
`docs/archive/2026/EXT-09-rect-boards.md`, `docs/archive/2026/DEAD-04-live-frozen-rapfi.md`.
