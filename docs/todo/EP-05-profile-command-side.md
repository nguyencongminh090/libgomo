---
id: EP-05-profile-command-side
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Build commands from a profile and its completion

## Scope
`encode::profileCommand` in `gomo_gomocup` (setup=, block=, terminator; today
`GomocupProtocol::extension`), `profile::completion` (today the `until=` predicate and
`matchesToken` in `Session`), GTP/KataGomo answer Unsupported.

## Don't
Move `ProtocolCommands` (planning library-use-case-layer); error classification is a callback.

## Traps
A terminal event must still end every Until command (Session's guard today).

## Done-when
Features in `docs/features.json` with `"todo": "EP-05"`, written when the todo starts.

## Evidence

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
