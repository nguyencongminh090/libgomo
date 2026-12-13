---
id: WKR-19-rapfi-fatal-style-margin
type: todo
size: M
status: active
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

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
