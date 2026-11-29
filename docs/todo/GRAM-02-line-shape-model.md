---
id: GRAM-02-line-shape-model
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Line shape model, C++ builder and tiered matcher

## Scope
Plain-struct line shapes (keyword or prefix, typed slots, the event they map to) with a C++
builder, and a matcher with the four precedence tiers of ADR-04 rule 3 (terminal, user/profile,
built-in non-terminal, generic fallback; declaration order inside a tier). A shape set compiles to
a `parse::LineParser`, so it plugs into today's adapters (ADR-02 seam).

## Don't
Record slots (GRAM-03), the generic typed line (GRAM-04: tier 4 returns today's plain
`UnparsedEvent` until then), framing (GRAM-05), porting any parser.

## Traps
A tier-2 shape must never claim a line a tier-1 shape matches, even if declared to. Keep matching
allocation-light: it runs on every info line.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-02-tests`: WHEN the gram02_ tests run THEN shapes match by tier then declaration order, a user shape cannot claim a terminal line, and a compiled shape set works as a LineParser
  (checked_by: `ctest --preset default -R '^gram02_' --no-tests=error --output-on-failure`).
- `GRAM-02-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
## Links
`include/gomo/parse/line_parser.hpp`, ADR-02 rule 3
