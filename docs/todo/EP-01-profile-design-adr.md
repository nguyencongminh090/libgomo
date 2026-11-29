---
id: EP-01-profile-design-adr
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Engine profile: design doc, ADR and the boundary feature

## Scope
After the owner approved planning `engine-profile` (2026-11-29): write ADR-05, the design doc
`docs/design/engine-profile.md` (model, where each part lives, what moves from gomo-cli), the
backlog todos EP-02..EP-07, and feature `EP-06-boundary` naming the dependency that must not exist
afterwards and the command that proves it (rule module-architecture).

## Don't
Move or write any code; that starts with EP-02.

## Traps
The design doc takes its own code (EP-08), so it does not collide with the todo codes (the
gomo-cli design took CLI-11 the same way).

## Done-when
Features `EP-01-docs` and `EP-01-boundary-feature` in `docs/features.json` (written by Claude on
the owner's "duyệt planning, làm EP-01"; the owner may want to glance at them).

## Evidence
- 2026-11-29: `EP-01-docs` and `EP-01-boundary-feature` checked_by exit 0; harness check 0
  findings. `EP-01-boundary-feature` fails (exit 1) when the design doc's command is changed.
- `EP-06-boundary` fails today (exit 1), as it must until gomo-cli moves (EP-06).
- Decisions not in the planning: the design doc is EP-08 (own code); the quoting tokenizer moves
  with the loader; `until=error` takes the error-reply test as a callback; CLI letter cells and
  the built-in name check stay in gomo-cli.
- 2026-11-30: the owner approved the three features added by script (`EP-01-docs`,
  `EP-01-boundary-feature`, `EP-06-boundary`).

## Links
`features/engine-profile/planning.md`, `docs/adr/ADR-05-engine-profile.md`,
`docs/design/engine-profile.md`
