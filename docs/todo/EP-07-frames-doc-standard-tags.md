---
id: EP-07-frames-doc-standard-tags
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design, EP-09-gomocup-profile-frames, EP-10-cli-frames-tags-docs]
planning: engine-profile
---
# frame, map and doc heads in the profile loader

## Scope
Library only (`gomo_profile`): `FrameDef` in the model, loader heads `frame`, `map` and `doc`,
and `userFrames(profile)` compiling frames into `parse::FrameKind`s plus the frame-to-event
mapping. The loader syntax comment in `loader.hpp` (the README points there).

Rescoped 2026-11-30 at todo start (task-size rule: the original EP-07 was larger than M). The
original scope is split over three todos of the same planning:
- EP-07 (this): the heads and the library side of frames.
- EP-09: GomocupEngine assembles profile frames (a Framer in the adapter, the abort trap).
- EP-10: gomo-cli wires frames, shows `doc` text and renders `gomo.cell`, `gomo.status`,
  `gomo.progress`; README and developer guide.

Owner decisions 2026-11-30 (asked at todo start):
- A file reaches the standard tags (and the Info/Message targets) through a new head
  `map <rule-or-frame> <target> [<to>=<from>...]`, not a key on `parse` (planning: the syntax
  grows by new heads only).
- A frame's body lines are one String field `lines`, joined by `\n`, beside `open` and `close`
  (Value stays closed, ADR-04).

## Don't
Add `option` (planning engine-capabilities-options). Change the `command` or `parse` heads or a
pinned error message. Add `frame`, `map` or `doc` lines to `rapfi.ext` or `tests/fixtures/ep06`
(they feed the EP-06 goldens and the legacy oracle).

## Traps
Frame names and parse rule names share one tag namespace. A `map` to a custom tag passes the
product's `shapeName` check too (gomo-cli reserves `about`).

## Done-when
Features in `docs/features.json` with `"todo": "EP-07"`, written when the todo starts.

## Evidence
- 2026-11-30, each feature's checked_by run as written after the review fixes, all exit 0:
  EP-07-frame, -map, -doc: "100% tests passed, 0 tests failed out of 1"; EP-07-compat: "... out
  of 24" and `git diff --quiet f5ad003` on the old profile tests, `tests/cli`, `tests/fixtures`;
  EP-07-suite: "100% tests passed, 0 tests failed out of 346" (live Rapfi tests skipped as
  before), "check-core-deps: OK", "check-cli-deps: OK", "check-format: OK", harness check 0
  findings, profile boundary greps clean.
- Code: `include/gomo/profile/profile.hpp` (`FrameDef`, `Profile::frames`/`findFrame`,
  `frameFields`, `checkFrameDef`; `checkCommandDef` rejects a doc with a control character),
  `include/gomo/profile/frames.hpp` + `src/profile/frames.cpp` (`userFrames`, `frameEvent`),
  `src/profile/loader.cpp` (heads `frame`, `map`, `doc`), syntax comment in `loader.hpp`.
  Tests: `tests/profile/frames_test.cpp` (ep07_frame, ep07_map, ep07_doc). Mutation check:
  dropping the newline join fails ep07_frame; dropping the already-mapped check fails ep07_map.
- Decisions (owner may review):
  - A frame's open/close/body patterns are found in the line (regex_search, like parse rules);
    groups are ignored. Without `body=` every line inside the frame is body.
  - `map` errors: a map to the default (`map r custom:r`, no pairs) is refused ("changes
    nothing"), so "already mapped" can be read from the map itself; a custom tag that names
    another parse rule or frame is refused (shared tag namespace, reviewer G1). A later
    `parse`/`frame` named like an earlier map's tag is not checked.
  - `doc` takes the rest of the line, words joined by one space; commands only.
  - `parse x` now fails when a frame `x` exists ("'x' is already a frame name"); it cannot
    fire for files without frames.
- Reviewer (2026-11-30): changes needed. Fixed: M1 (a second map after an identity map was
  accepted; row added), L1 (exact messages pinned), L2 (aborted frameEvent, bad close regex,
  parse rule mapped across calls, standard-tag type mismatch), L3-L5 (comments, braces).
  Recorded, not changed: G2 (`until=custom:<rule>` is not checked against a later map of that
  rule; documented in loader.hpp), G3 (gomo-cli now loads `frame`/`map`/`doc` lines instead of
  reporting them as unknown: `map` takes effect at once, `frame` waits for EP-10, `doc` is not
  shown yet, and its "(command, parse, rule, layout)" hint is stale; moved to EP-10).
- **Owner review (2026-12-01): approved.** The todo, its decisions above and its Claude-written
  features are accepted.

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
