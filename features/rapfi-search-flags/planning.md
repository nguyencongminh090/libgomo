---
id: rapfi-search-flags
type: planning
size: L
status: approved
owner: claude
created: 2026-12-13
supersedes: []
links: [ADR-13-search-flags-request, profile-request-encoder, engine-capabilities-options, language-bindings, ADR-05-engine-profile]
---
# Per-search multi-PV and wall second-move distance in the profile request

Size L: extends the profile request script grammar (`request when=`, a profile file format) and
possibly `SearchRequest`/`Limits` (public interface). Source: gomoku-vn P3 spike against
libgomo 8594a3e (`features/rapfi-engine/p3-report.md` in the gomoku-vn repo). Blocks their P4.

## Goal
`rapfi-v3.ext` makes Rapfi play the same move, eval and PV as gomoku-vn's JS layer in the two
cases the spike found different:
- G1: a search sends `YXNBEST {n}` with the search's PV count (n=1 may stay implicit).
  Today all 9 multi-PV analysis cases differ and `capabilities().maxMultiPv` is 0.
- G2: with a wall layout (non-empty `blocked`), the first mover's 2nd stone is at least 4
  (Chebyshev) from their 1st. Rapfi enforces it only through search commands:
  - Black to move, 2 stones on board (Black has 1): `YXPLAYSELF 4` instead of `YXNBEST n`.
  - White to move, 1 stone on board: `YXOPPDIST 4` (filters Black's reply at ply 1).
  - Only for opponent and hint searches; analysis and verify ignore it.

## Non-goals
Engine behaviour, the JS layer, the smaller items (see "Follow-up todos"), Gomocup `INFO` limits.

## Constraints
- Core must stay protocol-free (`scripts/check-core-deps.sh`); the profile owns Rapfi command text.
- `pvCount` is already a standard option (`kPvCountOption`, `setOption` while idle, capped by
  `maxMultiPv`), but it is a session setting, not a per-search value; `SearchRequest` has no PV count.
- `RequestCondition` (`src/profile/request.cpp` `evaluateCondition`) has `HasWalls`, `NoMoves`,
  `HasMoves` but no move-count or side-to-move test, and a search "purpose" does not exist in
  `SearchRequest` (opponent / hint / analysis / verify is a gomoku-vn notion).
- Request lines are validated against fixed placeholder sets at load time.
- Existing profiles and the C API / JSON schema v1 must keep working unchanged.

## Options
G1
- A. Host calls `setOption pvCount` before each search; profile declares
  `option pvCount type=int min=1 max=N setter="YXNBEST {value}"`. No grammar change; the host
  must remember to reset it. Smallest, but per-search intent lives outside the request.
- B. Add `multiPv` to `SearchRequest` (or `Limits`), a `{multi_pv}` placeholder and
  `request when=multi_pv line="YXNBEST {multi_pv}"`. Per-search, typed, JSON schema gains a field.
G2 (needs a way to tell "opponent/hint" from "analysis/verify")
- C. New conditions `walls_first_reply` (walls, 1 stone, White to move) and `walls_second_move`
  (walls, 2 stones, Black to move) plus a mutually exclusive `else` for the `YXNBEST` line.
  The host still decides purpose by not setting a flag.
- D. Typed field on `SearchRequest`, e.g. `minSecondMoveDistance` (int, default 0), with
  placeholders/conditions `{min_second_move_distance}` and `when=second_move_distance`; the
  profile maps move-count cases to `YXPLAYSELF`/`YXOPPDIST`. The host states intent
  explicitly, so analysis simply leaves it 0 and the profile stays free of purpose logic.

## Decision
Owner chose B for G1 and D for G2 (2026-12-13). Both are per-search host intent, so they are
typed fields on `SearchRequest`, not conditions on position shape (which would also hit analysis).
- G1: `SearchRequest::multiPv` (int, default 1, capped by `maxMultiPv`; the profile declares
  `maxMultiPv`). Placeholder `{multi_pv}`; condition `multi_pv` (value > 1).
  Profile: `request when=multi_pv line="YXNBEST {multi_pv}"`. n=1 stays implicit.
- G2: `SearchRequest::minSecondMoveDistance` (int, default 0 = none; the host passes 4 for walls
  in opponent and hint searches, so the value is not hard-coded in the library). Placeholder
  `{min_second_move_distance}`; conditions `second_move_black` (distance > 0, 2 stones, Black to
  move) and `second_move_white` (distance > 0, 1 stone, White to move).
  Profile: `YXPLAYSELF {min_second_move_distance}` and `YXOPPDIST {min_second_move_distance}`.
- Mutual exclusion: a general `unless=<condition>` modifier on request steps, so the `YXNBEST`
  line is `when=multi_pv unless=second_move_black`. Existing `when=` profiles are unchanged.
- JSON: both fields are optional additions to `startSearch` in schema v1 (absent = default), so
  no version bump; capabilities already carry `maxMultiPv`.
- An ADR records the grammar and `SearchRequest` change (module-architecture rule).

- Conditions choose by stone count and side to move, never by the host flag alone: the profile
  sends `YXPLAYSELF`/`YXOPPDIST` only when `minSecondMoveDistance` > 0 and the count and side match
  (stone count excludes walls). Any other position sends `YXNBEST n`, or nothing when n=1.
- Both fields set (`minSecondMoveDistance` > 0 and `multiPv` > 1): the distance command wins and
  the search is single PV (live-proven by gomoku-vn). Documented, not an error. Their host never
  combines them (opponent and hint always use n=1).
- gomoku-vn confirmed (2026-12-13) that this matches `RuleMapper.searchCommand`.

## Open questions
(none)

## Follow-up todos (each at most M, not blocked by the decision)
1. `fatal regex="^ERROR"` in `rapfi-v3.ext`, plus an idle-time error event or documented
   `state()` check.
2. `option styleMargin` (`INFO STYLE_MARGIN {value}`) in `rapfi-v3.ext`.
3. Classic (non-ESM) build of `worker_transport.mjs`.
4. Size: 574,506 B raw is 50 KB over gomoku-vn's +0.5 MB budget; measure what can go
   (`docs/notes/2026-12-03-wasm-size.md`).
