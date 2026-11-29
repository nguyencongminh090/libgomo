---
id: EP-04-profile-parse-side
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Apply a profile's shapes to an adapter's parse side

## Scope
`profile::userShapes` into `Tier::User` through the adapter's `extraParser` seam; the Gomocup
terminal-sample warnings (today `checkGomocupParseRules`) move into `gomo_gomocup`.

## Don't
Change ShapeSet tiers or the adapters' built-in shapes.

## Traps
Reader threads share the compiled shapes: build them once, immutable afterwards.

## Done-when
Features in `docs/features.json` with `"todo": "EP-04"`, written when the todo starts.

## Evidence

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
