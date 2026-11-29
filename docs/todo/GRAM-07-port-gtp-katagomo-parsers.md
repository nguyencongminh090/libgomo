---
id: GRAM-07-port-gtp-katagomo-parsers
type: todo
size: M
status: backlog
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
## Links
`src/parse/gtp_parser.cpp`, `src/gtp/gtp_engine.cpp`, `src/katagomo/katagomo_engine.cpp`
