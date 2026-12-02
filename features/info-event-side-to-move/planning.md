---
id: info-event-side-to-move
type: planning
size: L
status: draft
owner: claude
created: 2026-12-02
supersedes: []
links: [detailed-search-analysis, engine-capabilities-options, language-bindings]
---
# Side to move and Black view on search info

Size L: changes the public `InfoEvent` type that every adapter, the CLI and the aggregator read.

## Goal
Each `InfoEvent` carries who is to move, so an application can show Black-view scores and win
rates without remembering the position of the search (owner answer 5: Black view on each
`InfoEvent`). A helper turns a `Score` or a win rate into Black's point of view.

## Non-goals
Aggregating iterations (library-use-case-layer). New score kinds. Changing parsers to need a
position.

## Constraints
- `Score` is "from the side to move" (`score.hpp`); `Candidate::winrate` is "perspective as
  reported by the engine" and Rapfi's perspective is **not verified** (feedback report section 4).
  Mate output of Rapfi is not verified either.
- Parsers are pure and run on transcripts without an engine (`detailed-search-analysis`); the
  adapter knows the position (`position_`), the parser does not.
- `InfoEvent` also gains `pvCount` (`frame-typed-fields`); both members go at the end together.
- Adding a member at the end of `InfoEvent` keeps aggregate initialisation and defaulted `==`.
- Three places treat every type other than Info/Message/Unparsed as terminal (`isTerminal`);
  do not add an event type.

## Evidence from the gomoku-vn golden fixtures (2026-12-02)
Checked with libgomo's real `parseGomocupLine` on `gomoku-vn/server/tests/fixtures/engine/*.txt`
(the new Rapfi build, ucilike mode):
- `MESSAGE depth 2-2 ev +M3 ...` gives `MateIn 3`; `ev -M2` gives `MatedIn 2`; `ev -61` gives
  `Eval -61`. These work.
- `ev +M*` and `ev -M*` (mate of unknown distance) give **no score**: a gap in the parser. The
  application keeps this as its own state without a distance; a consumer must never read a missing
  number as 0.
- Letter coordinates in `pv G8` and `pv K8 J9` parse into the principal variation. Works.
- `multipv 2` lines give a candidate and, as designed, no top-level score or PV.
- 952 of the fixtures' lines (all `INFO PV 0 / NUMPV / DEPTH / EVAL / WINRATE / BESTLINE / PV DONE`
  detail lines) come back as `UnparsedEvent`. **Win rate in this build exists only in that
  detail block** (`INFO WINRATE 0.385981`); the `MESSAGE` line carries none. Reading it needs a
  profile frame for `INFO PV ... INFO PV DONE` (frames exist, ADR-05; no Rapfi V3 frame is
  written yet).
- Perspective: `white-to-move.txt` has `ev -61` with `WINRATE 0.386`, and the mate fixture
  `+M3` with `WINRATE 1`. Eval and win rate agree in direction, consistent with "side to move",
  but a transcript has no position, so this is consistent with the claim and not proof. The
  application derives the side from stone parity; the library can do the same from its Position.

## Options
- **A. `std::optional<Side> sideToMove` on `InfoEvent`**, stamped by the adapter in `deliver`
  from the search's position (`position.sideToMove()` at start). Empty for Command-driven output
  without a position. Parsers stay pure.
- **B. Parser takes a position.** Breaks the pure parsers and the offline transcripts.
- **C. Helper only** (`blackView(score, side)`), app tracks the side itself. What gomoku-vn avoids.
- **D. Normalise in the adapter** (store Black-view scores). Hides the engine's number and breaks
  `Score`'s documented meaning.
- Win rate: add `WinratePerspective` (`SideToMove | Black | White | Unknown`) declared by the
  profile and read with the event, or normalise in a helper. Needs the Rapfi fixtures to decide.

## Decision
Proposed, not decided: **A + the helper from C**, win rate perspective declared in the profile.
The mate and win rate formats are now checked (evidence above); two parser/profile changes follow
from it: `+M*`/`-M*` and the Rapfi V3 detail-block frame for win rate.

## Open questions
- Unknown-distance mate: decided with gomoku-vn: new kinds, not `MateIn` with an empty distance.
  Proposed `Score::Kind::MateUnknown` and `MatedUnknown` (the pair mirrors `MateIn`/`MatedIn`,
  `value` unused). Adding enumerators can break `switch` statements under warnings-as-errors
  (CLI view models); the todo lists them.
- The `INFO ... PV DONE` detail block: see `frame-typed-fields` (a frame cannot yield typed fields
  today).
- Is the side the one to move at search start, or at the PV's first move (they match for the
  best line, not for candidate lines of a ponder search)?
