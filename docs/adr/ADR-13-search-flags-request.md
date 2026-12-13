---
id: ADR-13-search-flags-request
type: adr
size: L
status: active
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-09-profile-request-encoding, ADR-12-json-c-api-and-worker-transport]
---
# Per-search multi-PV and second-move distance in SearchRequest

An architecture decision from the planning `rapfi-search-flags`. Immutable; supersede it with a new one.

## Context
gomoku-vn's P3 spike (libgomo 8594a3e, real Rapfi) found that `rapfi-v3.ext` cannot send two
commands that change the engine's moves: `YXNBEST n` (multi-PV) and, for the wall rule, `YXPLAYSELF 4`
or `YXOPPDIST 4` in place of `YXNBEST`. The request script (ADR-09) tests only position shape, and
`SearchRequest` carries no PV count or purpose. A position-shape condition would also apply the wall
distance to analysis and verify searches, which must ignore it.

## Decision
Both are per-search host intent, so both are typed fields on `SearchRequest` (core stays
protocol-free) and the profile maps them to Rapfi commands.
- `SearchRequest::multiPv` (int, default 1, capped by `maxMultiPv`). Placeholder `{multi_pv}`,
  condition `multi_pv` (value > 1). Profile: `request when=multi_pv line="YXNBEST {multi_pv}"`.
- `SearchRequest::minSecondMoveDistance` (int, default 0 = off; the host passes 4 for walls in
  opponent and hint searches). Placeholder `{min_second_move_distance}`; conditions
  `second_move_black` (distance > 0, 2 stones, Black to move) and `second_move_white` (distance > 0,
  1 stone, White to move). Stone count excludes walls.
- New `unless=<condition>` modifier on request steps (default: no exclusion), so the `YXNBEST` line
  reads `when=multi_pv unless=second_move_black`. Existing `when=` profiles keep their meaning.
- If both fields are set, the distance command wins and the search is single PV.
- JSON `startSearch` gains both fields as optional members in schema v1 (absent = default).
  No version bump.

## Consequences
- The library hard-codes no wall rule; the host supplies the distance and the profile supplies the
  command text and the count/side conditions.
- `SearchRequest` and the profile grammar grow; custom `RequestEncoder`s see the new fields and may
  ignore them. Old profiles and JSON clients are unaffected.
- The wall second-move behaviour depends on Rapfi's search commands, not its config; it is verified
  live (optional tests) and by the encoder unit tests.
