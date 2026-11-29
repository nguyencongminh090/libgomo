---
id: GRAM-09-command-shapes-encoding
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Command shapes and token formatting for encoding

## Scope
Encode with the same token types (ADR-04, last paragraph): `setter` (`INFO key value`) becomes a
first-class command shape beside name/args/block/terminator, and the Gomocup, GTP and KataGomo
encoders format through the GRAM-01 formatters instead of building strings by hand.

## Don't
Change any line on the wire; existing encoder tests stay unedited.

## Traps
`Value`'s default `format` and the new formatters must agree, or extension commands change their
wire text.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-09-tests`: WHEN the gram09_ tests run THEN every encoder emits byte-identical lines and a setter command formats as INFO key value
  (checked_by: `ctest --preset default -R '^gram09_' --no-tests=error --output-on-failure`).
- `GRAM-09-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
2026-11-29 (orchestrator wave 6; brief by opus designer, code by codex high):
- `command_port.hpp`: `Setter{verb = "INFO", key, Value}` with `formatSetter` and
  `setterCommand`, a factory, not a `Command` member (owner decision 2026-11-29), so
  `commandLines`, `canExecute` and designated initializers are unchanged.
- `format(Value)` delegates int, double and Coord to the `lex::` formatters, so encode and parse
  agree by construction; Bool and the absolute-colour Move keep their own formatting.
- The Gomocup, GTP and KataGomo encoders use `lex::formatInt`, `formatCoord`, `formatMove` and
  `formatSetter`. GTP `maxTime s.mmm` keeps a local formatter (no GRAM-01 unit produces it).
- New `gomo_encode_tests` with a frozen copy of today's encoders and `format(Value)` as oracle;
  matrix covers turnTime 0/1/999/1000/1001/123456 ms, analyze intervals 0/9/10/15 ms,
  `INT64_MAX` nodes, and a 626-wide board where the GTP vertex is refused.
- Fix round 1: one test line exceeded 100 columns after clang-format; restructured.
- Deviation (from the brief, reviewer 2026-11-29): `apps/` was out of scope, so gomo-cli's
  `gomocupSetupLines` and `GomocupProtocol::extension` still build `INFO` lines with
  `std::to_string` (wire output identical); moving them onto `formatSetter` is a follow-up.
- Verification:
  - `ctest --preset default -R '^gram09_' --no-tests=error --output-on-failure`: 6/6 passed.
  - GRAM-09-suite (build, `ctest --preset default`, check-core-deps, check-format): 318/318
    passed, all scripts passed; harness-check: 0 findings.
## Links
`include/gomo/core/command_port.hpp`, `src/gomocup/gomocup_encode.cpp`, `src/gtp/gtp_encode.cpp`, `src/katagomo/katagomo_encode.cpp`
