---
id: GRAM-08-cli-rules-on-shapes
type: todo
size: M
status: done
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
2026-11-29 (orchestrator wave 6; brief by opus designer, code by codex medium):
- `extensionLineParser` (apps/gomo-cli/wiring/gomocup_protocol.*) builds one `grammar::ShapeSet`:
  tier 1 = Gomocup terminal lines (`parserShape` over `isTerminal(parseGomocupLine)`) and the
  ABOUT reply (`parserShape` over `parseAboutLine`); tier 2 = one regex `customShape` per rule in
  file order. A tier-1 line returns `UnparsedEvent{line}`, so `gomocupLineParser` results are as
  before. No library file changed; no Gomocup ShapeSet accessor needed.
- ABOUT sits in tier 1 here (ADR-04 lists it in tier 3) because user rules never could claim it
  and `identify()` and the stop nudge depend on it. `parseAboutLine` stays hand-written (a
  GRAM-03 Record would accept `name="a",version="b"`, which it rejects today).
- Owner decision 2026-11-29: `kProtectedLines` is kept as `kTerminalSamples` (load-time warning
  samples only), because the existing `cli09_rules` test requires the four rejections and the
  `'7,7'` message; the run-time guard is now tier 1. `gram08_samples` checks tier 1 protects
  every sample. This deviates from the todo's "remove kProtectedLines" wording.
- `fieldValue` uses `lex::parseInt`, `parseDouble`, `parseCoord`; the `< Position::kMaxSide`
  bound stays. A frozen copy of the old rules (`tests/cli/legacy_ext_rules.*`) is the oracle.
- Deviation (reviewer 2026-11-29): `ExtType` is kept; only `fieldValue` moved onto `lex::`
  (the brief kept `extension_file.hpp` types read-only). `gram08_samples` holds its own copy of
  the nine samples, so a sample added to `kTerminalSamples` is not checked automatically.
- Follow-up: `gomocupSetupLines` and `GomocupProtocol::extension` still build `INFO` lines by
  hand instead of GRAM-09's `formatSetter`.
- Verification:
  - `ctest --preset default -R '^gram08_' --no-tests=error --output-on-failure`: 6/6 passed.
  - GRAM-08-suite (build, `ctest --preset default`, check-core-deps, check-cli-deps,
    check-format): 318/318 passed, all scripts passed; harness-check: 0 findings.
## Links
`apps/gomo-cli/wiring/gomocup_protocol.cpp`, `apps/gomo-cli/core/extension_file.hpp`, `scripts/check-cli-deps.sh`
