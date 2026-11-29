---
id: GRAM-06-port-gomocup-parser
type: todo
size: M
status: done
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
2026-11-29 (orchestrator wave 5; brief by opus designer, code by codex high):
- `parseGomocupLine` is a function-local static `ShapeSet`. Terminal tier: move (Coord), `SWAP`,
  `ERROR ` (prefix + Text), bare `ERROR`. Builtin tier: UCI-like MESSAGE as a Record (Blank,
  `leadingKey`), Bestline and the Rapfi `|` form, each with and without `[Pondering] `; every
  MESSAGE mapper falls back to a plain MessageEvent. The `|` form uses `lex::splitFields` /
  `splitLexemes`, not a Record (a Record skips empty fields and gives a key its whole field).
- Removed private helpers: startsWith, trim, split, toInt, toNonNegative, toCoord, toCount,
  toScore, toDuration, toPercentRate, toPath, toRankTag, parseInfo, parseNormalInfo. A frozen
  copy of the old parser (`tests/parse/legacy_gomocup_parser.*`) is the test oracle.
- Kept as before: `5-x`/`5-` give depth 5; `MESSAGE\tx`, bare `MESSAGE`, `ERROR\tfoo` stay
  Unparsed (prefix with one space); `MESSAGE  x` keeps text `" x"`; record fields are walked in
  order (`depth 5 depth x`).
- Owner-approved differences (2026-11-29): plain integer counts between 2^53 and 9e18 are now
  exact; CR and LF inside a line count as blanks (`\r7,7` is a BestMove). Plus the GRAM-01 ones
  (NaN count, counts above ~9e18). Unparsed lines now carry guessed tokens (equality unchanged).
- Parse time on the Rapfi fixtures (96 lines, Debug build, `./build/default/tests/gomo_parse_tests
  -tc="gram06_bench*" -s`): legacy 6875 ns/line, shapes 22098 ns/line (about 3.2x slower).
  `gram06_bench` is a measurement only (asserts `n > 0`); it does not guard a regression.
- Verification:
  - `ctest --preset default -R '^gram06_' --no-tests=error --output-on-failure`: 5/5 passed.
  - GRAM-06-suite (build, `ctest --preset default`, check-core-deps, check-format): 306/306
    passed, all scripts passed; `node scripts/harness/harness-check.mjs`: 0 findings.
## Links
`src/parse/gomocup_parser.cpp`, `tests/parse/`, `tests/fixtures/`
