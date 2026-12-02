---
id: ADR-10-info-event-side-to-move
type: adr
size: L
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [info-event-side-to-move, frame-typed-fields, detailed-search-analysis, ADR-01-info-event-candidates]
---
# Search info carries the side to move; unknown-distance mates get their own kinds
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
`Score` is "from the side to move" and `Candidate::winrate` is "perspective as reported by the
engine". An application showing Black-view scores must remember the position of every search.
Parsers are pure and run on transcripts without an engine, so they cannot know the position; the
adapter can. gomoku-vn's golden fixtures show `ev +M*` / `-M*` (mate of unknown distance) parse to
no score, and a consumer must never read a missing number as 0. Planning
`features/info-event-side-to-move/planning.md` was approved by the owner on 2026-12-02.

## Decision
1. **`std::optional<Side> sideToMove` on `InfoEvent` (option A)**, stamped by the adapter in
   `deliver` from the search's position at search start (the root). Empty for Command-driven output
   without a position. Candidate lines of a ponder search keep the root perspective. Parsers stay
   pure.
2. **A helper `blackView(score, side)`** (from option C) turns a `Score` or win rate into Black's
   point of view. Normalising in the adapter (option D) and giving the parser a position (option B)
   are rejected.
3. **Win rate perspective is declared in the profile** (`WinratePerspective`: `SideToMove | Black |
   White | Unknown`) and read with the event. The Rapfi perspective stays unverified until proven
   with a position; the profile is where it is corrected.
4. **New kinds `Score::Kind::MateUnknown` and `MatedUnknown`** (agreed with gomoku-vn), mirroring
   `MateIn`/`MatedIn` with `value` unused. The parser maps `+M*` and `-M*` to them.
5. **`pvCount` (`std::optional<int>`)** is appended to `InfoEvent` together with `sideToMove` (see
   ADR-11). Both go at the end, so aggregate initialisation and the defaulted `==` keep working.
6. **No new `SearchEvent` alternative**; `isTerminal` is still decided in one place (ADR-01).

## Consequences
- Adding enumerators can break `switch` statements under warnings-as-errors (CLI view models); the
  todo lists them.
- Every adapter, the CLI, the aggregator and the JSON schema read the two new members.
- Offline transcripts parse as before, with `sideToMove` empty.
