---
id: ADR-11-frame-typed-fields
type: adr
size: L
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [frame-typed-fields, info-event-side-to-move, detailed-search-analysis, ADR-05-engine-profile, ADR-10-info-event-side-to-move]
---
# A profile frame yields typed fields
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
Rapfi V3 prints a detail block (`INFO PV 0` ... `INFO PV DONE` with `NUMPV`, `DEPTH`, `EVAL`,
`WINRATE`, `BESTLINE`). In gomoku-vn's fixtures all 952 of its lines are `UnparsedEvent`, and the
win rate exists only there. A profile frame (ADR-05) completes into an event from exactly three
string fields (`open`, `lines`, `close`), and a string cannot become `depth`, `score` or `winrate`.
Planning `features/frame-typed-fields/planning.md` was approved by the owner on 2026-12-02.

## Decision
1. **Typed captures in the frame (option A).** A frame definition gains per-line field rules, for
   example `field winrate regex="^INFO WINRATE (\S+)$" type=double` and `field eval
   regex="^INFO EVAL (\S+)$" type=score`. The matched values join the three string fields in the
   `map`. One new profile keyword and a type list shared with `parse ... fields=name:type`.
2. **One block, one `InfoEvent`**: `depth`, `nodes`, `score`, `elapsed`, the best line, and one
   candidate whose `rank` is the PV index plus one and whose `winrate` is the block's win rate.
3. **`NUMPV` becomes `std::optional<int> pvCount` on `InfoEvent`** (ADR-10), carried on every event
   so an aggregator can apply gomoku-vn's rule: an iteration starts when index 0 reappears and is
   complete with `pvCount` distinct indexes; a missing `NUMPV` makes the iteration complete as it is.
4. **Iteration is the aggregator's rule** (`library-use-case-layer`), not a frame's. The detail
   block and the `MESSAGE` line of one iteration give two events until an aggregator exists.
5. **The win rate scale is declared by the profile**; `INFO WINRATE 1` is 1.0 on a 0..1 scale.
6. Rejected: running line shapes over the body (B, implicit merge rule), a built-in Rapfi
   aggregator in `gomo_gomocup` (C, code per engine version), raw `CustomEvent` (D).

## Consequences
- Parsers stay pure and total and run on transcripts without an engine.
- A Rapfi V3 detail-block frame ships as profile text; other engines' blocks reuse the mechanism.
- The profile syntax grows by one keyword; existing profiles load unchanged.
