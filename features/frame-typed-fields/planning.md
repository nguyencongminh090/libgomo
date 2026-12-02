---
id: frame-typed-fields
type: planning
size: L
status: draft
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-profile, info-event-side-to-move, profile-request-encoder, detailed-search-analysis]
---
# Typed fields from a multi-line frame (Rapfi V3 detail block)

Size L: extends the public profile format and `EventMap`.

## Goal
Read the Rapfi V3 detail block as typed data from a profile, with no engine-specific C++:

```
INFO PV 0          <- open
INFO NUMPV 1
INFO DEPTH 2
INFO SELDEPTH 2
INFO NODES 1
INFO TOTALNODES 2
INFO TOTALTIME 0
INFO SPEED 2000
INFO EVAL +M3      <- or -61
INFO WINRATE 1     <- the only place this build prints a win rate
INFO BESTLINE 6,7
INFO PV DONE       <- close
```

One block becomes one `InfoEvent` with `depth`, `nodes`, `score`, `elapsed`, the best line, and one
candidate whose `rank` is the PV index plus one and whose `winrate` is the block's win rate. gomoku-vn's P3 parity needs it (the win rate exists only here).

## Structure of the real output (gomoku-vn fixtures, 2026-12-02)
With `multipv` on, one iteration prints one block per PV index: `INFO PV 0` ... `INFO PV DONE`,
each followed by its `MESSAGE depth d-s multipv k ...` line, then `INFO PV 1` ... and so on up to
`NUMPV - 1`, all with the same `DEPTH` (`white-to-move.txt`: NUMPV 2; `wall-portal-style1.txt`:
NUMPV 4; the mate and error fixtures: NUMPV 1). A budget cut can leave a trailing partial iteration
(only `PV 0`). gomoku-vn takes the last complete iteration (every index 0..NUMPV-1 present) as the
final result and earlier complete ones as history.

## Non-goals
Merging the block with the `MESSAGE depth ...` line of the same iteration (aggregation, see
`detailed-search-analysis` and `library-use-case-layer`). The frame gives one event per block and
keeps what a consumer needs to group them: the PV index and `NUMPV` (as `rank` and a count) and the
depth. Deciding that an iteration is complete, and dropping a trailing partial one, is the
aggregator's rule; gomoku-vn's rule above is the first input to `library-use-case-layer`. Other engines' blocks in the first step.

## Constraints
- Today a profile `frame` (ADR-05) completes into an event through `map` from exactly three
  **string** fields: `open`, `lines` (the body joined by `\n`) and `close` (`frames.hpp`,
  `frameFields()`; `src/profile/frames.cpp`). A string cannot become `depth`, `score` or
  `winrate`, so a profile frame cannot yield this `InfoEvent` today. Checked by reading the code,
  not by running this block through it.
- Without a frame all 952 detail lines of the gomoku-vn fixtures are `UnparsedEvent`.
- No new `SearchEvent` alternative (`isTerminal` is decided in one place, ADR-01).
- Score formats `+M3`, `-M2`, `-61` already parse; `+M*` needs the new Score kinds
  (`info-event-side-to-move`).
- Parsers stay pure and total; they must run on transcripts without an engine.

## Options
- **A. Typed captures in the frame.** A frame definition gains per-line field rules, for example
  `field winrate regex="^INFO WINRATE (\S+)$" type=double` and
  `field eval regex="^INFO EVAL (\S+)$" type=score`; the matched values join the three string
  fields in the `map`. Pure data; one new profile keyword and a type list shared with the
  existing `parse ... fields=name:type` syntax.
- **B. Run the profile's line shapes over the body** and merge the per-line results into one
  `InfoEvent` (last value wins, per field). Reuses shapes, but the merge rule per field is implicit
  and hard to read in a profile.
- **C. A built-in Rapfi detail-block aggregator in `gomo_gomocup`.** Fast; each engine version
  needs code, against the data-driven goal.
- **D. Emit the raw block as a `CustomEvent`** and let the application parse it. What gomoku-vn
  does today; no gain for them.

## Decision
Proposed, not decided: **A**. It keeps updates for new Rapfi versions in profile text, and the
same mechanism covers any engine that prints a labelled block.

## Open questions
- Settled with gomoku-vn (2026-12-02): the iteration rule belongs to the aggregator
  (`library-use-case-layer`), not to a frame. `NUMPV` becomes a typed optional member of
  `InfoEvent` (proposed `std::optional<int> pvCount`, appended at the end so aggregate
  initialisation and `==` keep working; shown in the JSON schema), not a `CustomEvent` field.
  Their rule needs exactly three fields per event: PV index (candidate `rank` = index + 1), `pvCount`
  and `depth`. An iteration starts when index 0 appears again and is complete with `pvCount`
  distinct indexes. When `NUMPV` is missing from a block they treat that iteration as complete as it
  is (Purpose.js: `size === (numpv || size)`, corrected by gomoku-vn); the aggregator should offer the
  same fallback, which is one more reason to carry `pvCount` on every `InfoEvent`.
- The block and the `MESSAGE` line of one iteration give two events; acceptable until an
  aggregator exists?
- Does `INFO WINRATE 1` mean 1.0 (a 0..1 fraction) in every build? (`0.385981` and `1` in the
  fixtures.)
