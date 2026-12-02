---
id: ADR-09-profile-request-encoding
type: adr
size: L
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [profile-request-encoder, transport-block-write, engine-capabilities-options, ADR-05-engine-profile, ADR-07-transport-write-lines]
---
# The search request script is profile data
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
`defaultGomocupRequest` hard-codes the script that starts a search and returns `Unsupported` for
non-empty `Rules::extensions` or a non-default layout; `gomocupSetupLines` and `gomocupWallLines`
exist but are not wired in. Caro (`rule 8`), walls, portals, torus and `YXBLOCK` therefore need a
custom `RequestEncoder`, and a new Rapfi version means new code. AUD-08: `YXBLOCK` survives `START`
and a board block without `x,y,3` lines clears walls. Planning
`features/profile-request-encoder/planning.md` was approved by the owner on 2026-12-02.

## Decision
1. **Profile request template with a C++ escape hatch (option C).** Start with a template in the
   profile (option A) for Rapfi V3: ordered steps with conditions (`when rect`, `per wall cell`,
   `per portal`), a rule table (`board rule + extension -> id`), setter templates and the block
   shape (head, entry template, extra entries, terminator). A `RequestEncoder` stays available for
   what the template cannot say.
2. **Application data names.** Caro is `Rules::extensions["variant"] = "caro"` mapped to `INFO
   rule 8`; walls, portals and torus use the existing `BoardLayout::blocked`, `portals`, `torus`;
   a rectangle is `Position::create(w, h)` (RECTSTART when w != h). Renju is not engine-mapped.
3. **Root exclusions are a per-search option `rootExclusions`**, a `std::vector<Coord>` and the
   complete list for one search (full replace). Every search script begins with `YXBLOCKRESET`;
   `YXBLOCK` with every excluded cell, then `DONE`, follows only when the list is not empty. The
   encoder resets, the caller never does. Nothing relies on engine-side accumulation.
4. **First-move zones stay application-side**: Rapfi cannot be confined to a zone.
5. **Walls are cells of value 3** and every YXBOARD/BOARD block carries its `x,y,3` lines
   (grouped as one unit by ADR-07).
6. A request script stays a pure function of the `SearchRequest`; it runs under the adapter lock.

## Consequences
- The profile syntax grows by request heads; `defaultGomocupRequest` becomes the first profile.
- Rapfi V3 only needs RECTSTART and rule 8; V2 profiles keep the current script.
- No rule logic enters the core (no win or forbidden-move checking).
- Depends on ADR-07 for unit writes and on ADR-08 for the options the template sets.
