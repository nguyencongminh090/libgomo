---
id: GRAM-06-port-gomocup-parser
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Port the Gomocup parser onto shapes

## Scope
Rewrite `parseGomocupLine` as a built-in shape set (terminal: move, `SWAP`, `ERROR`; built-in:
`MESSAGE` with the Record forms, plain MESSAGE), using GRAM-01..04. Remove the private helpers it
no longer needs. Measure parse time per line before and after on a recorded Rapfi stream from
`tests/fixtures` and record it in Evidence.

## Don't
Change behaviour; edit any existing parser or adapter test.

## Traps
`[Pondering]` prefix, `Bestline`, `ERROR` without a space, `multipv` without a summary: the
existing tests cover these; run them first and keep them green at each step.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-06-tests`: WHEN the gram06_ tests run THEN the shape-based parser returns the same events as the old one for every fixture line
  (checked_by: `ctest --preset default -R '^gram06_' --no-tests=error --output-on-failure`).
- `GRAM-06-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
## Links
`src/parse/gomocup_parser.cpp`, `tests/parse/`, `tests/fixtures/`
