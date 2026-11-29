---
id: GRAM-07-port-gtp-katagomo-parsers
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Port the GTP and KataGomo parsers onto shapes and frames

## Scope
Rewrite `parseGtpAnalyzeLine` and the GTP reply handling on shapes, and move `GtpEngine` and
`KataGomoEngine` onto the GTP envelope frame of GRAM-05. Remove helpers made redundant by GRAM-01.

## Don't
Change behaviour or the adapters' public interfaces; edit existing tests.

## Traps
GTP rules in ADR-02 rule 3: a custom parser sees body lines first, reply headers never; a parser
that consumes the final `play X` loses the move. Keep both invariants.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-07-tests`: WHEN the gram07_ tests run THEN GTP and KataGomo adapters behave as before on every existing scenario, now through shapes and the envelope frame
  (checked_by: `ctest --preset default -R '^gram07_' --no-tests=error --output-on-failure`).
- `GRAM-07-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
2026-11-29 (orchestrator wave 5; brief by opus designer, code by Claude sonnet high):
- `gtp_parser.cpp`: toNumber, tokens, trimRight replaced by `lex::` units (parseNatural, parseInt
  with explicit int64 range checks, splitLexemes, restOfLine); `parseGtpAnalyzeLine` gates on a
  keyword shape `info` via `matchShape`. GTP decision left by GRAM-01: an `inf`/`nan` winrate
  stays readable (a from_chars helper), so the entry stays valid and only the winrate is dropped.
- `GtpEngine` frames replies with a `parse::Framer` holding `gtpReplyFrame()` and builds the
  reply with `readGtpReply`; `inReply_`, `replyOk_`, `replyText_` removed. Correlation
  (`pending_`), Busy, the queue, ids and `analyzing_` stay adapter state. Analysis `info` lines
  and lines the custom parser consumes are not fed to the framer, so the reply text is as before.
  The framer is touched only on the reader thread under `mutex_`; lock order unchanged.
- Owner decision 2026-11-29: KataGomoEngine is not moved onto the reply frame (it reads Gomocup
  lines and delivers `=`, `?` and blank lines as UnparsedEvent; a frame would swallow them).
  `gram07_kata` pins today's behaviour.
- Frozen copy of the old parser in `tests/parse/legacy_gtp_parser.*` is the oracle.
- Verification:
  - `ctest --preset default -R '^gram07_' --no-tests=error --output-on-failure`: 9/9 passed.
  - GRAM-07-suite (build, `ctest --preset default`, check-core-deps, check-format): 306/306
    passed, all scripts passed; `node scripts/harness/harness-check.mjs`: 0 findings.
## Links
`src/parse/gtp_parser.cpp`, `src/gtp/gtp_engine.cpp`, `src/katagomo/katagomo_engine.cpp`
