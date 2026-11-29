---
id: 2026-11-29-gram-run-leftovers
type: note
size: S
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: [GRAM-01-typed-lexical-units, GRAM-08-cli-rules-on-shapes]
---
# Small leftovers from the GRAM-01..09 run

## What
Two S-size gaps from the reviewer pass and an executor question, not yet worth a todo:
- `gram08_terminal` builds the rule parser without `checkGomocupParseRules`, a state the real
  load path never reaches; add a test through the load path (do not rename or edit the old one).
- `lex::formatDuration` can print a millisecond value above INT_MAX that `lex::parseDuration`
  rejects (GRAM-01 executor question); decide whether durations must round-trip.
- Gomocup parse is about 3.2x slower after GRAM-06 (Debug, 6.9 -> 22.1 us/line, partly
  `guessTokens` on every fallback line); no budget exists, so nothing to fix unless one is set.

## Outcome
