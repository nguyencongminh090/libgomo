---
id: GRAM-09-command-shapes-encoding
type: todo
size: M
status: backlog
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
## Links
`include/gomo/core/command_port.hpp`, `src/gomocup/gomocup_encode.cpp`, `src/gtp/gtp_encode.cpp`, `src/katagomo/katagomo_encode.cpp`
