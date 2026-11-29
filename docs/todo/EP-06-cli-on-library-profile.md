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
Owner decision 2026-11-30 (option c): the `tests/cli/` files that use `ExtCommandDef`,
`ExtParseRule`, `parseExtensionFile` or `checkGomocupParseRules` (cli23, cli24, custom_panel,
extension_file, extension_session, gram08_rules, gram10_info, legacy_ext_rules) keep compiling
against a frozen legacy copy of those types in `tests/`, as GRAM-08 did with
`legacy_ext_rules`; the gate greps `apps/gomo-cli` only. New EP-06 tests load the same `.ext`
files through `profile::load` and compare with the legacy copy, so the old tests stay the oracle.
From EP-05: gomo-cli's `GomocupProtocol::extension`, `gomocupSetupLines`, `wallLines` and
`Session`'s `until` predicate / `matchesToken` are still its own (the `ep05_oracle` reference).
Switch them to `encode::profileCommand`, `encode::gomocupSetupLines`/`gomocupWallLines` and
`profile::completion`/`matchesToken` (keep `RequestSink::until`'s cancel/nudge wrapper in the
app), and move `ep05_oracle` onto a frozen copy like `ep03_oracle`/`ep04_oracle`.

## Done-when
Features in `docs/features.json` with `"todo": "EP-06"`, written when the todo starts.

## Evidence

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
