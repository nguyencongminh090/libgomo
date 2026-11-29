---
id: GRAM-04-generic-typed-line
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Typed tokens in UnparsedEvent (the generic line)

## Scope
Add `tokens` to `UnparsedEvent` (ADR-04 rule 4): the best-effort typed reading with the fixed
guess order Move, Coord, Int, Count, Double, Text, each token marked as guessed. Tier 4 of the
matcher fills it.

## Don't
Change what the existing parsers return for a line they already understand.

## Traps
`UnparsedEvent` has 19 references in include/src/apps; designated initializers keep compiling,
but `operator==` now compares tokens: tests that compare an UnparsedEvent built by hand must still
pass without being edited, so decide whether hand-built events and parser-built ones compare equal
(for example by leaving `tokens` out of equality) and record why in a comment.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-04-tests`: WHEN the gram04_ tests run THEN an unmatched line keeps its text and gains guessed typed tokens in the documented order
  (checked_by: `ctest --preset default -R '^gram04_' --no-tests=error --output-on-failure`).
- `GRAM-04-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
## Links
`include/gomo/core/search_event.hpp`
