---
id: EP-02-profile-model
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Profile model and declarative event mapping in the library

## Scope
New target `gomo_profile` (`include/gomo/profile/`, `src/profile/`, links core and parse only):
`Profile`, `CommandDef`, `ArgType`, `Until`, `ShapeDef`, `Source`, and `EventMap` (targets
`info`, `message`, `custom <tag>`) with the standard tags `gomo.cell`, `gomo.status`,
`gomo.progress`. Doc comments on every public name.

## Don't
Touch gomo-cli; add a loader (EP-03).

## Traps
Keep `<regex>` out of `gomo_core`; the profile headers must pass the EP-06 boundary greps.

## Done-when
Features in `docs/features.json` with `"todo": "EP-02"`, written when the todo starts.

## Evidence
- 2026-11-30: all five `EP-02-*` features exit 0 (suite: 331 ctest entries incl.
  `build_release`, `dist01_install_consumer`, `style_doc_comments`, ctest coverage; deps and
  format checks). Code: `include/gomo/profile/profile.hpp`, `src/profile/profile.cpp`,
  `tests/profile/profile_test.cpp`; the dist consumer now requires and links `gomo::profile`.
- Decisions not in the planning (owner may review):
  - The model holds no `<regex>`: `ShapeDef::pattern` is text; compiling is EP-03/EP-04.
  - `FrameDef` is left to EP-07 (frames come with the `frame` head).
  - Info targets: `score` is an Int as `Score::Eval`; an added `mate` (n >= 0 MateIn n,
    n < 0 MatedIn -n); `elapsed` Int ms; `pv` Coord or Coords. `candidates`: one Candidate
    per match from `candidate.rank/move/score/mate/visits/winrate/drawrate/pv`.
  - Message: exactly one field to `text`, any type, via `format(Value)`. Info and Message drop
    unmapped fields; Custom with an empty table keeps all fields in line order.
  - Standard tags: unknown fields and any other `gomo.*` tag are rejected; `value` of
    `gomo.cell` and `gomo.status` takes any type.
  - `checkShapeDef` allows a Coords field (the extension syntax still rejects it; EP-03 keeps
    that), so `pv` can be filled once a syntax produces Coords.
  - `Profile::findShape` added beside `find`/`commandNames`.
  - `ShapeDef::name` (the rule name) where the design sketch said `tag`; the tag is `map.tag`.
- GCC 15 -O3 `free-nonheap-object` on `vector<pair<string, Value>>::assign`; copy-construct
  per field instead (comment in `toEvent`), as BUILD-01.

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
