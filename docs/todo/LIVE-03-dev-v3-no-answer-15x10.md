---
id: LIVE-03-dev-v3-no-answer-15x10
type: todo
size: M
status: done
owner: claude
created: 2026-11-30
supersedes: []
links: [LIVE-02-ext09-live-abort-on-failure, EXT-09-rect-boards, LIVE-01-force-live-test, AUD-12-dev-v3-build-release-stale]
planning: 
---
# The dev Rapfi V3 build-release binary gives no answer on a 15x10 board

## Scope
`ext09_live` (`tests/live/rapfi_live_test.cpp`, "Rapfi V3 plays on a 15x10 board after
RECTSTART") fails against the dev Rapfi V3 binary
(`../../Lab/Rapfi_V3_PTR/dev/rapfi/build-release/pbrain-rapfi`): `REQUIRE(sink.wait(10s))`
times out, no move comes back. The distributed V3
(`../../Lab/Rapfi_V3_PTR/dev/rapfi/gomoku-portal-ui-distribute/pbrain-rapfi`) passes the same
case. Since LIVE-02 this is a normal doctest failure, not an abort.
Find out why, following the bugfix chain: reproduce, find the root cause, decide whose it is.
- Ours (RECTSTART, board setup, the wire text libgomo sends, the read side): fix it, add a
  regression check that stays, write the fix-log entry.
- Rapfi's (dev build config, missing weights/config next to the binary, a dev regression):
  record the answer in an audit and the handoff; no library change.

## Don't
- Do not weaken or skip `ext09_live`, or change what it asserts, to make it pass.
- Do not change the Rapfi sources or its build in `../../Lab`; it is not this repo.
- Do not touch the lifetime-contract docs question from LIVE-02 (`Transport::start` vs
  `GomocupEngine`); it is a separate owner decision.

## Traps
- Start with the raw wire: run the dev binary by hand (or gomo-cli with a raw log) and send the
  same `RECTSTART 15,10` / `BOARD` / `TURN` sequence; compare with the distributed V3.
- Rapfi reads `config.toml` and its weights from the working directory (the test sets it to the
  binary's folder); a dev build folder may lack them or carry a config without rectangular
  boards. Check stderr / `MESSAGE` / `ERROR` lines, not only the move.
- AUD-08: V3 may drop a command written right after its move; LIVE-02 notes YXSHOWINFO puts V3
  in GUI mode where unknown commands get no reply. Rule both out.
- 10 s may simply be too short for a cold dev binary (weight load); measure before assuming.

## Done-when
Acceptance lives in `docs/features.json`: `LIVE-03-*` features, added with the owner.

## Evidence
Answer: Rapfi's, not ours (audit AUD-12). `build-release/pbrain-rapfi` (2026-10-08) is
byte-identical (sha256 `31d25ff4...`) to `gomoku-portal-ui-distribute/pbrain-rapfi.bak-pre-caro`,
built before rectangular boards (dev `gomocup.cpp` 2026-10-27 has `rectStart()`).
- Wire logged through a `tee` wrapper during `ext09_live`: we send `RECTSTART 15,10`,
  `INFO rule 0`, `INFO timeout_turn 1000`, `BOARD`, `7,4,1`, `8,4,2`, `DONE`, `YXSTOP`; the dev
  binary answers `ERROR Rectangular board is not supported.`, `ERROR No game has been started.`
  and `ERROR Unknown command:` for the board lines. The distributed V3 answers `8,5`.
- Same bytes run from the distribute folder (config.toml and weights load): same refusal; after
  `START 15` it plays. Not config, not AUD-08/YXSHOWINFO (none sent), not timing (instant ERROR).
- 10 s timeout: ERROR lines are MessageEvents (GOMO-04); DeadlineEngine stops at 1 s + 5 s grace
  and errors at ~11 s, after the test's 10 s wait. Works as designed.
- No library change, no fix-log entry, `ext09_live` unchanged. Features LIVE-03-ours/audit/checks
  drafted by Claude, each `checked_by` run before flipping.
- **Owner review (2026-12-01): approved.** The three LIVE-03 features are accepted.

## Links
`tests/live/rapfi_live_test.cpp`, `docs/todo/LIVE-02-ext09-live-abort-on-failure.md`,
fix-log `LIVE-02-01-live-test-listener-dies-first`, `docs/archive/2026/EXT-09-rect-boards.md`.
