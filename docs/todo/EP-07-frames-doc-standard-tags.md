---
id: EP-07-frames-doc-standard-tags
type: todo
size: M
status: active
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

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
