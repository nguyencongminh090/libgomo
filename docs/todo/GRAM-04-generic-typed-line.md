---
id: GRAM-04-generic-typed-line
type: todo
size: M
status: done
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
2026-11-29 (orchestrator wave 3; brief by sonnet designer, code by agy neon-medium):
- `token.hpp`: `lex::GuessedToken{token, column, length}`, `lex::guessToken` (fixed order Move,
  Coord, Int, Count with K/M/G/T suffix, Double, else Text) and `lex::guessTokens(line)`.
- `UnparsedEvent` gains `std::vector<lex::GuessedToken> tokens{}`; `UnparsedEvent{line}` and every
  existing use compile unchanged. Only the `ShapeSet::match` fallback fills `tokens`.
- Decision (allowed by this todo's Traps): `UnparsedEvent::operator==` compares `line` only.
  This differs from ADR-04's Consequences sentence "code that compares events compares the new
  field too"; the reason is in a comment beside the operator.
- Verification:
  - `ctest --preset default -R '^gram04_' --no-tests=error --output-on-failure`: 4/4 passed.
  - GRAM-04-suite (build, `ctest --preset default`, check-core-deps, check-format): 284/284
    passed, all scripts passed; `node scripts/harness/harness-check.mjs`: 0 findings.
## Links
`include/gomo/core/search_event.hpp`
