---
id: EP-03-profile-loader
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Text loader for the extension syntax in the library

## Scope
`profile::load(file, text, Profile&)`: today's `command` and `parse` lines, errors with
file:line, unknown heads (`rule`, `layout`) returned to the caller. The quoting tokenizer moves
from `apps/gomo-cli/core/tokenizer` into the library; gomo-cli uses it from there.

## Don't
Change the syntax or an error message pinned by gomo-cli tests; move rule/layout handling.

## Traps
The built-in CLI name check is gomo-cli's: the loader cannot know product command words.

## Done-when
Features in `docs/features.json` with `"todo": "EP-03"`, written when the todo starts.

## Evidence

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
