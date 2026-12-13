---
id: WKR-17-second-move-distance
type: todo
size: M
status: active
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request]
planning: rapfi-search-flags
---
# Wall second-move distance in SearchRequest and the profile

## Scope
Add `SearchRequest::minSecondMoveDistance` (default 0), placeholder `{min_second_move_distance}` and conditions `second_move_black` and `second_move_white` (stone count excludes walls). In `rapfi-v3.ext` add `YXPLAYSELF` / `YXOPPDIST` lines and put `unless=second_move_black` on the `YXNBEST` line. Document that the distance command wins over multiPv.

## Don't
No wall rule logic in core. No JSON change (WKR-18).

## Traps
Depends on WKR-15 and WKR-16. Walls are not stones. White to move after one Black stone, so check side to move as well as count.

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-17"`); `harness-track WKR-17` lists them.

## Evidence
2026-12-14. The encode check passed with the WKR-17 CTest filter.
Both wall positions produced the exact setup and distance command. The loader rejected an
unguarded placeholder and encoding rejected a skipped distance line. See AUD-24.

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
