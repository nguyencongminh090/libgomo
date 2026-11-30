---
id: AUD-12-dev-v3-build-release-stale
type: audit
size: S
status: active
owner: claude
created: 2026-11-30
supersedes: []
links: [LIVE-03-dev-v3-no-answer-15x10, LIVE-02-ext09-live-abort-on-failure, AUD-08-rapfi-extension-findings]
---
# Audit: the dev Rapfi V3 build-release binary is a stale build without rectangular boards
A non-bug decision or review. Immutable; supersede it with a new one.

## Context
Todo LIVE-03: `ext09_live` (15x10 board after `RECTSTART`) fails against
`Lab/Rapfi_V3_PTR/dev/rapfi/build-release/pbrain-rapfi` with `REQUIRE(sink.wait(10s))` timing
out, and passes against `.../gomoku-portal-ui-distribute/pbrain-rapfi` in about 1 s.

Findings, all run 2026-11-30:

- **The binary is stale.** `build-release/pbrain-rapfi` (and its `.ninja_log`) is dated
  2026-10-08 21:36 and is byte-identical (sha256 `31d25ff4...`) to
  `gomoku-portal-ui-distribute/pbrain-rapfi.bak-pre-caro`. The dev source
  `Rapfi/command/gomocup.cpp` is dated 2026-10-27 and handles `RECTSTART` (`rectStart()`); the
  distributed binary (2026-10-30) was built after it. `strings` finds
  `Rectangular board is not supported` in the build-release binary and not in the distributed one.
- **The engine refuses `RECTSTART` at once.** Wire logged through a `tee` wrapper during the
  test: libgomo sends `RECTSTART 15,10`, `INFO rule 0`, `INFO timeout_turn 1000`, `BOARD`,
  `7,4,1`, `8,4,2`, `DONE`, then `YXSTOP`. The dev binary answers
  `ERROR Rectangular board is not supported.`, `ERROR No game has been started.`, then
  `ERROR Unknown command:` for each board line and `DONE`. The distributed V3 answers the same
  wire text with a move (`8,5`).
- **Not config or weights.** The same bytes (`.bak-pre-caro`) run from the distribute folder,
  where `config.toml` and the weights load, refuse `RECTSTART` the same way and play normally
  after `START 15`.
- **Not AUD-08 or YXSHOWINFO.** No `YXSHOWINFO` is sent; the refusal is the immediate reply to
  `RECTSTART`, not a command dropped after a move.
- **Not timing.** The ERROR lines come back at once; a cold load is not the cause.
- **Why the test sees a bare timeout.** Gomocup `ERROR` lines during a search are MessageEvents
  (GOMO-04), so no terminal event comes from the engine. DeadlineEngine works as designed: at
  turnTime + grace (1 s + 5 s) it sends stop (`YXSTOP` above), re-arms for one more grace and
  ends the search with `ErrorEvent{"engine did not answer"}` at about 11 s, after the test's
  10 s `wait`. No library hang.

## Decision
The cause is Rapfi's: `build-release` was never rebuilt after rectangular-board support landed.
No libgomo change, no fix-log entry. `ext09_live` is unchanged; it passes against the
distributed V3, which is the binary the handoff names for live V3 checks. Rebuilding
`build-release` is the Rapfi owner's call (`Lab` is not this repo).

Observations, not built (candidate owner questions):
- A refused setup command (`RECTSTART` answered by `ERROR`) reaches a caller only as a timeout
  about turnTime + 2 x grace later, never as the engine's own error text.
- `ext09_live` waits 10 s, shorter than that error path, so it fails with a bare timeout
  instead of the ErrorEvent.

## Status
active
## Supersedes
none
