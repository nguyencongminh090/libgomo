---
id: GRAM-01-typed-lexical-units
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Public typed lexical units in the core

## Scope
Add a public, I/O-free token layer in core (ADR-04 rules 4 and 6): a lexeme splitter (whitespace
plus given separators, with column positions) and converters for Int, Count (K/M/G suffix), Range
(`10-12`), Score (eval or mate), Coord (`x,y`), Move (`x,y,c`, relative colour), Rate
(percent or 0..1), Text (rest of line), each returning an optional typed value. Each converter has
a matching formatter for encoding. Document how they relate to `Value`.

## Don't
Change any parser, adapter or gomo-cli code yet; the private helpers stay until GRAM-06/07.

## Traps
Copy behaviour, not names: the current helpers differ in edge cases (`toCount` decimals,
`toScore` mate signs, GTP `toNumber`). Write tests from the existing parser tests' inputs so the
new converters accept exactly what the parsers accept today.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-01-tests`: WHEN the gram01_ tests run THEN every converter accepts the inputs the current parsers accept and rejects the rest, and format/parse round-trips
  (checked_by: `ctest --preset default -R '^gram01_' --no-tests=error --output-on-failure`).
- `GRAM-01-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
## Links
`src/parse/gomocup_parser.cpp` helpers, `src/parse/gtp_parser.cpp` helpers, `include/gomo/core/value.hpp`
