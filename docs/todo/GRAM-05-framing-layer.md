---
id: GRAM-05-framing-layer
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Framing layer for multi-line engine output

## Scope
A stateful framing layer in front of the semantic mapping (ADR-04 rule 5): a frame kind is an open
shape, body shapes and a close shape; per-engine state, on the reader thread, never blocking. Prove
generality with two frame kinds in tests: Rapfi `INFO PV i` ... `INFO PV DONE` and the GTP reply
envelope (`=`/`?` header with optional id, body, blank line).

## Don't
Move `GtpEngine` onto it (GRAM-07); change reply-to-command correlation or Busy.

## Traps
A frame left open when the engine dies or a terminal line arrives must not swallow the terminal
line: a terminal shape always closes or aborts the open frame first.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-05-tests`: WHEN the gram05_ tests run THEN both frame kinds assemble from line sequences, an interrupted frame never hides a terminal line
  (checked_by: `ctest --preset default -R '^gram05_' --no-tests=error --output-on-failure`).
- `GRAM-05-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
## Links
YixinBoard `src/engine/gomocup_protocol.h` (INFO PV state machine), `include/gomo/parse/gtp_parser.hpp`
