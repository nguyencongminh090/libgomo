---
id: GRAM-08-cli-rules-on-shapes
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# gomo-cli parse rules on shapes; remove kProtectedLines

## Scope
gomo-cli extension parse rules become tier-2 shapes; a regex stays one kind of shape matcher, so
existing extension files keep loading. Terminal protection comes from tier 1: remove
`kProtectedLines` and its check in `checkGomocupParseRules`. Replace `ExtType`/`fieldValue` with
the GRAM-01 converters.

## Don't
Change the extension file syntax; add a text shape syntax (engine-profile).

## Traps
A rule that matched a protected line used to be rejected at load with an error message; with tiers
it would load and simply never win. Keep a load-time warning so authors still learn about it.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-08-tests`: WHEN the gram08_ tests run THEN existing extension files load and parse as before, and a rule aimed at a terminal line is reported and never claims it
  (checked_by: `ctest --preset default -R '^gram08_' --no-tests=error --output-on-failure`).
- `GRAM-08-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
## Links
`apps/gomo-cli/wiring/gomocup_protocol.cpp`, `apps/gomo-cli/core/extension_file.hpp`, `scripts/check-cli-deps.sh`
