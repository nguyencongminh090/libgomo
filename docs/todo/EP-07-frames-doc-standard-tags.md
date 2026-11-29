---
id: EP-07-frames-doc-standard-tags
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# frame and doc heads, standard-tag rendering, docs

## Scope
Loader heads `frame` (a FrameKind into the adapter's Framer) and `doc`; gomo-cli shows
`gomo.cell`, `gomo.status`, `gomo.progress`; README and developer guide sections.

## Don't
Add `option` (planning engine-capabilities-options).

## Traps
A frame interrupted by a terminal line is aborted (Framer rule); its events must not be lost.

## Done-when
Features in `docs/features.json` with `"todo": "EP-07"`, written when the todo starts.

## Evidence

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
