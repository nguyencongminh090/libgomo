---
id: GRAM-03-record-slot
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Record slot type for key-value text

## Scope
A `Record` slot (ADR-04 rule 2): pair form (`key value`, `key=value`, `key="value"`), field
separator (space, `|`, `, `), known keys with slot types, unknown keys skipped, a key that ends the
record (e.g. `pv` taking the rest).

## Don't
Port `parseInfo`/`parseNormalInfo` (GRAM-06); nested records.

## Traps
The three real sub-languages differ: `depth 10-12 ev 34 n 1.2M pv ...` (pv takes the rest),
`Depth ... | ... | ...` with `(n)` rank tags, ABOUT `name="...", version="..."`. Test all three with
lines copied from existing parser tests and fixtures.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-03-tests`: WHEN the gram03_ tests run THEN the three observed sub-languages parse into the expected typed fields and unknown keys are skipped
  (checked_by: `ctest --preset default -R '^gram03_' --no-tests=error --output-on-failure`).
- `GRAM-03-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
2026-11-29 (orchestrator wave 3; brief by sonnet designer, code by codex medium):
- New `include/gomo/core/record.hpp` (`gomo::grammar`): `RecordSpec` (pair form Blank|Equals,
  delimiter, typed known keys, `keepUnknown`, `leadingKey`), `readRecord` -> `Record` of
  `RecordField{key, text, optional<lex::Token>}` with `find` (last key wins) and `get<T>`,
  `checkRecordSpec`. `line_shape.hpp`: `Slot::record`, `SlotValue::record`,
  `ShapeMatch::record`, `ShapeBuilder::record`; a Record slot is kind Text, so it must be last.
- Not in the planning's parameter list: `keepUnknown` (off by default, so unknown keys are
  skipped) keeps rank tags, bare ranges and PV fields for GRAM-06; `leadingKey` requires the
  first field to have a known key. A known key whose value fails to parse keeps an empty value.
- The `, ` delimiter is written `,` with blanks allowed around it, so `name="a",version="b"` is
  accepted (more lenient than today's ABOUT parser; GRAM-08 must check "parse as before").
- Verification:
  - `ctest --preset default -R '^gram03_' --no-tests=error --output-on-failure`: 5/5 passed.
  - GRAM-03-suite (build, `ctest --preset default`, check-core-deps, check-format): 284/284
    passed, all scripts passed; `node scripts/harness/harness-check.mjs`: 0 findings.
## Links
`src/parse/gomocup_parser.cpp` (`parseInfo`, `parseNormalInfo`), `apps/gomo-cli/wiring/gomocup_protocol.cpp` (`parseAboutLine`)
