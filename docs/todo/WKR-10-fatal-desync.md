---
id: WKR-10-fatal-desync
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-capabilities-options, ADR-08-engine-capabilities-and-options, AUD-17-profile-fatal-desync]
planning: engine-capabilities-options
---
# Fatal error patterns and the Desynced state

## Scope
Add profile fatal error patterns (`ERROR Unknown command*`). A match ends the search with an `ErrorEvent`, sets `Desynced`, and later searches answer `NotReady` until the transport is replaced.

## Don't
Do not change the GOMO-04 rule for lines the profile does not mark fatal.

## Traps
Depends on WKR-08. Only the explicit ERROR line enters `Desynced`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

- Added `EngineState { Ready, Busy, Desynced, Closed }` and defaulted virtual `EnginePort::state()`
  in `include/gomo/core/engine_port.hpp`, overridden on `GomocupEngine`, `GtpEngine`,
  `KataGomoEngine` and `DeadlineEngine`.
- Added `FatalErrorDef`, `Profile::fatalErrors`, `fatal regex="<ECMAScript>"` in
  `gomo::profile::load`, `profile::fatalErrorMatcher` and `gomocupProfileFatalErrors`, wired into
  `GomocupEngine` and `gomo-cli` (`EngineStackOptions` / `main.cpp`). See `AUD-17`.
- `wkr10_loader` and `wkr10_desync` passed (`ctest --preset default -R 'wkr10_' --no-tests=error --output-on-failure`):
  verifies loader validation/layering, fatal `"ERROR Unknown command: 3"` ending a search with
  `ErrorEvent{"engine desynced: ..."}`, `EngineState::Desynced` on `GomocupEngine` and
  `DeadlineEngine` (including re-entrantly inside the sink callback), `NotReady` on subsequent
  `startSearch`/`setOption`/`execute` without writes, recovery on a replacement transport,
  GOMO-04 preservation for non-matching `ERROR` lines and profiles without fatal patterns, explicit
  `ERROR`-only restriction (ignoring `MESSAGE`, unparsed and custom-parser `ErrorEvent`s), open
  frame aborting, forced-command drop, `Until` termination, idle fatal `ERROR`s and late fatal
  `ERROR`s after a `DeadlineEngine` timeout.
- End-to-end CLI verification: `gomo-cli --json --script` against `fake_gomocup --search-error --error-text "Unknown command: 3"`
  with a profile declaring `fatal regex="^ERROR Unknown command"` emitted
  `{"type":"error","message":"engine desynced: ERROR Unknown command: 3"}` (exit 1); against
  `fake_gomocup --search-error` (`ERROR fake warning`) with the same profile it returned
  `{"type":"bestmove","move":"h8","depth":"1","score":"0"}` (exit 0).
- Full `WKR-10-suite` passed: 381/381 CTest entries passed (including `build_release` at `-O3 -Werror`,
  `dist01_install_consumer`, `ctest_coverage` and style checks; 7 optional live tests skipped),
  plus `scripts/check-core-deps.sh`, `scripts/check-thread-free-deps.sh`, `scripts/check-format.sh`,
  `scripts/check-doc-comments.sh`, `scripts/check-line-length.sh` and `node scripts/harness/harness-check.mjs` (0 errors).

## Links
[ADR-08-engine-capabilities-and-options](../adr/ADR-08-engine-capabilities-and-options.md)
[AUD-17-profile-fatal-desync](../audit/AUD-17-profile-fatal-desync.md)
