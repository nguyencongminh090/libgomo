---
id: EP-02-profile-model
type: todo
size: M
status: backlog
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

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
