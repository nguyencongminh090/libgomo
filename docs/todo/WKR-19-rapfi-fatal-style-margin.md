---
id: WKR-19-rapfi-fatal-style-margin
type: todo
size: M
status: done
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request]
planning: rapfi-search-flags
---
# Rapfi V3 fatal ERROR pattern and STYLE_MARGIN option

## Scope
Add `fatal regex="^ERROR"` and `option styleMargin type=int ... setter="INFO STYLE_MARGIN {value}"` to `rapfi-v3.ext`. State the host must read `state()` for idle desync (no error event is emitted while idle) in the profile doc.

## Don't
No change to the fatal mechanism itself.

## Traps
Check the range of STYLE_MARGIN against Rapfi; gomoku-vn sends 60 for Troll style.

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-19"`); `harness-track WKR-19` lists them.

## Evidence
2026-12-14. The C API regression stayed ready before the profile change. After adding
the fatal pattern, the WKR-19 CTest filter passed. MESSAGE text containing ERROR kept
the engine ready. An idle ERROR Unknown command changed the state to desynced without
an event, also verified through WorkerTransport.

Both checks passed with `ctest --preset default -R 'wkr19_' --no-tests=error --output-on-failure`.
The C API wrote INFO STYLE_MARGIN for 60, 0 and 6000 and rejected -1 and 6001
without writing. Confirmed the range against live Rapfi V3 (AUD-25). All 38 Worker
and smoke checks passed, along with formatting and core dependency checks.

`node tests/wasm/replay_fixtures.mjs` passed using the existing Wasm build. The
shipped profile stops at the fixture error. A second replay without the fatal
rule preserves full coverage of all 79 detail blocks across four fixtures.

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
[AUD-25](../audit/AUD-25-rapfi-fatal-style-margin.md)
