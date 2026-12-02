---
id: profile-request-encoder
type: planning
size: L
status: draft
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-profile, extensible-engine-commands, transport-block-write, engine-capabilities-options]
---
# Profile-driven request encoding (rules, layout, walls, options)

Size L: moves the hard-coded Gomocup search script into profile data, a public interface.

## Goal
The script that starts a search (START or RECTSTART, rule, layout, options, position block) is
described by the engine profile, so Caro (`rule 8`), walls, portals, torus and `YXBLOCK` work with
no custom `RequestEncoder`, and a new Rapfi version changes profile text, not code (owner answers
4 and 9). Walls are cells with value 3 inside the position block; every YXBOARD/BOARD block
carries its `x,y,3` lines (AUD-08: a block without them clears the walls). First-move zones
are **not** engine data: Rapfi cannot be confined to a zone (a `YXBLOCK` of every other cell empties
its root-move list and it falls back to all candidates, `EngineService.js:100-105` in gomoku-vn),
so the application picks that move itself. `YXBLOCK` serves root exclusions only.

## Non-goals
New rule logic in the core (no win or forbidden-move checking). A profile for engines other than
Gomocup in the first step.

## Constraints
- `defaultGomocupRequest` returns `Unsupported` for non-empty `Rules::extensions` or a
  non-default layout; `gomocupSetupLines` and `gomocupWallLines` exist but are not wired in.
- `YXBLOCK` (root exclusions) survives `START`; only `YXBLOCKRESET` or
  `YXBLOCKUNDO` remove entries (AUD-08). The encoder must know what is already set.
- Rapfi V3 only: needs RECTSTART and rule 8; V2 does not.
- The profile layer already carries commands, shapes and frames (ADR-05); the request side is new.
- A request script is a pure function of the `SearchRequest` (it runs under the adapter lock).

## Options
- **A. Request template in the profile:** ordered steps with conditions (`when rect`, `per wall
  cell`, `per portal`), a rule table (`board rule + extension -> id`), setter templates, and the
  block shape (head, entry template, extra entries, terminator).
- **B. Ship a Rapfi V3 encoder in C++** and keep the profile for output only. Faster, but each
  engine version needs code; contradicts owner answer 9.
- **C. A and B:** profile-driven for the common cases, escape hatch to a `RequestEncoder`.

## Names proposed for the application's data (gomoku-vn: "names are yours")
Plain data, as `Value` entries or typed fields:
- Board rule freestyle | standard | caro: `Rules::board` for freestyle and standard; Caro as
  `Rules::extensions["variant"] = "caro"` (a string), mapped by the profile's rule table to
  `INFO rule 8`. Renju is not engine-mapped by the application today.
- Board size or rectangle: `Position::create(w, h)` (RECTSTART when w != h), nothing new.
- Walls, portals, torus: the existing `BoardLayout::blocked`, `portals`, `torus`.
- First-move zones: application side, no key (see Goal).
- `rootExclusions`: a per-search option `rootExclusions`, a `std::vector<Coord>`
  (`engine-capabilities-options`).
Every search script begins with `YXBLOCKRESET` (the whole list is re-sent on a retry); `YXBLOCK` cells follow only when cells are excluded
(gomoku-vn's encoder today). The encoder resets, the caller never does. Key names accepted by
gomoku-vn (2026-12-02).

## Decision
Proposed, not decided: **C**, starting with A for Rapfi V3. Needs the `Rules` and
`BoardLayout` extension keys named in the profile (`caro`, `yxblock`) agreed with gomoku-vn.

## Open questions
- Answered by gomoku-vn: root exclusions are per search and the encoder resets with `YXBLOCKRESET`
  at the start of every search script; key names accepted; first-move zones are app-side.
- Answered by gomoku-vn: `rootExclusions` is the complete list for one search. A retry sends
  `YXBLOCKRESET`, then `YXBLOCK` with every excluded cell so far plus the new one, then `DONE`;
  nothing relies on engine-side accumulation. The next move starts with `YXBLOCKRESET` only. The
  option is therefore a full replace per search, and an empty list writes no `YXBLOCK` block.
