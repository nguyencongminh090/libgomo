---
id: WKR-07-frame-typed-fields
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [frame-typed-fields, ADR-11-frame-typed-fields]
planning: frame-typed-fields
---
# Typed field captures in profile frames

## Scope
Add `field <name> regex=... type=...` to the profile `frame` syntax and join the typed values to `open`/`lines`/`close` in `map`. Ship the Rapfi V3 detail-block frame (`INFO PV n` to `INFO PV DONE`) so one block gives one `InfoEvent` (depth, nodes, score, elapsed, best line, a candidate with `rank = index + 1` and `winrate`, `pvCount` from `NUMPV`). Test on the gomoku-vn fixtures.

## Don't
No iteration or aggregation rule (`library-use-case-layer`). No new `SearchEvent` alternative.

## Traps
Depends on WKR-05 and WKR-06. The win-rate scale comes from the profile.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

- 2026-12-02: Baseline smoke passed. `ctest --preset default -R 'wkr07_' --no-tests=error
  --output-on-failure` passed `wkr07_syntax`. All 10 targeted existing profile tests passed.
  The WKR-06 diagnostic now names `scale` as a valid key. The legacy encoder oracle continues
  to check its original value types and rejects the newly added `Score` type.
- 2026-12-02: Both `wkr07_*` CTest entries passed. The replay test fed all four gomoku-vn
  transcripts (workspace revision `449964b4`) through the Gomocup adapter with `rapfi-v3.ext`.
  It observed 79 completed blocks and one `InfoEvent` per block, with no `UnparsedEvent` in
  the search stream. Each candidate retained its own score and variation. Rank 1 supplied the
  top-level score and variation, in keeping with ADR-01.
- `gomo-cli --batch --json` with the shipped profile returned `g8`, depth 26 and score `+M3`
  from a replay restricted to the mate fixture's detail feed and final move. With live Rapfi V3
  and `detail 2`, a depth-4 search after `play h8` and `play i8` returned `i9` and score `+106`.
- The full `WKR-07-suite` command passed. CTest reported 377/377, including the Release build,
  installed-package consumer, optional live Rapfi V2 and V3 tests, and style checks. The separate
  core-dependency, format and harness commands passed. The CLI oracle switches fail explicitly
  if the new output-only `Score` type reaches their command-argument cases.
- The read-only review approved the implementation and fixture coverage. A subsequent Rapfi
  `MESSAGE` event can replace the CLI's candidate row and clear its displayed win rate.

## Links
[ADR-11-frame-typed-fields](../adr/ADR-11-frame-typed-fields.md)
[AUD-15-profile-frame-field-mapping](../audit/AUD-15-profile-frame-field-mapping.md)
