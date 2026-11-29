---
id: EP-06-cli-on-library-profile
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# gomo-cli runs on the library profile

## Scope
gomo-cli loads `--ext` through `profile::load`, keeps `rule`/`layout`, CLI cell notation and its
built-in name check, and drops its own command/parse-rule syntax and regex wiring.

## Don't
Edit the existing extension tests to make them pass; existing `.ext` files must load unchanged.

## Traps
Feature `EP-06-boundary` (written in EP-01) is the proof; run it last.

## Done-when
Features in `docs/features.json` with `"todo": "EP-06"`, written when the todo starts.

## Evidence

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
