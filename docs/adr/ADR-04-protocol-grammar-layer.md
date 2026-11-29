---
id: ADR-04-protocol-grammar-layer
type: adr
size: L
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: [protocol-grammar, AUD-10-gomocup-protocol-grammar, ADR-02-extensible-engine-commands, engine-profile, GRAM-01-typed-lexical-units, GRAM-02-line-shape-model, GRAM-03-record-slot, GRAM-04-generic-typed-line, GRAM-05-framing-layer, GRAM-06-port-gomocup-parser, GRAM-07-port-gtp-katagomo-parsers, GRAM-08-cli-rules-on-shapes, GRAM-09-command-shapes-encoding]
---
# Engine text is parsed through typed tokens, line shapes and frames, all as data
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
ADR-02 opened extension points (`LineParser`, `chainParsers`, `CustomEvent`, `Value`, `Command`),
but the layer between a raw line and a `SearchEvent` is still hand-written code (AUD-10 section 6):
- the same lexical units (coordinate, count, score, ...) are typed four times: private helpers in
  `gomocup_parser.cpp`, private helpers in `gtp_parser.cpp`, `Value` in core, and `ExtType` with
  `fieldValue` in gomo-cli; none is public;
- built-in line rules are an if-chain in `parseGomocupLine`, user rules are regexes in gomo-cli,
  and a hard-coded `kProtectedLines` list keeps user rules off terminal lines;
- `LineParser` sees one line at a time, so engine-sent blocks (`INFO PV i` ... `INFO PV DONE`)
  cannot be expressed.
AUD-10 shows Gomocup is a small typed language: a few token types, four command shapes (atom,
call, setter, block), a handful of reply shapes. Supporting user-defined engines without
per-command code (the goal of `engine-profile`) needs that language modelled as data. Planning
`features/protocol-grammar/planning.md` was approved by the owner on 2026-11-29.

## Decision
Parsing goes through four layers: lexer (lexemes), shape match (typed slots), framing (blocks),
semantic mapping (`SearchEvent`). Six rules, as approved in the planning:

1. **One shape data model; a C++ builder first, text syntax later.** Shapes are plain structs.
   The built-in Gomocup, GTP and KataGomo rules are written with the C++ builder, so the model is
   used by the library itself. A text syntax is only a loader into the same structs; its form is
   decided with the profile file format in `engine-profile`.
2. **Key-value text is a `Record` slot type**, not a nested shape: pair form (`key value`,
   `key=value`, `key="value"`), field separator (space, `|`, `, `), known keys with slot types,
   unknown keys skipped. All three observed sub-languages are flat (`parseInfo`,
   `parseNormalInfo`, gomo-cli `parseAboutLine`).
3. **Fixed precedence tiers, declaration order inside a tier**: (1) protocol-terminal shapes
   (move, `SWAP`, fatal `ERROR`), which no user shape can claim; (2) user and profile shapes;
   (3) built-in non-terminal shapes; (4) the generic typed line, which never fails. Tier 1
   replaces `kProtectedLines`; the order keeps ADR-02's "custom first" and its terminal guard.
4. **The generic line lives in `UnparsedEvent`**: it keeps `line` and gains `tokens`, a
   best-effort typed reading. `SearchEvent` stays the same closed variant. Token types live in the
   I/O-free core.
5. **Framing is a stateful layer in front of the semantic mapping**, per engine, on the reader
   thread, never blocking. It must express the GTP reply envelope (`=`/`?` header with optional id,
   body, blank line). Reply-to-command correlation and Busy stay adapter state.
6. **The slot type resolves ambiguity.** The lexer only splits into lexemes; the matched shape's
   slot types convert them. The generic fallback uses a fixed, documented guess order (Move, Coord,
   Int, Count, Double, Text) and marks the result as a guess. No multi-reading lexer.

Commands use the same token types for formatting; `setter` (`INFO key value`) becomes a first-class
command shape beside `Command`'s name/args/block/terminator.

## Consequences
- New public headers for tokens and shapes in core, and for framing in `gomo::parse`;
  `scripts/check-core-deps.sh` keeps the core free of I/O, threads and regex-heavy dependencies.
- `UnparsedEvent` gains a field: code that builds it with designated initializers keeps compiling;
  code that compares events compares the new field too.
- The Gomocup, GTP and KataGomo parsers are rewritten on shapes with identical behaviour; the
  existing parser and adapter tests are the safety net and are not edited (session-loop rule).
- gomo-cli's regex parse rules keep loading: a regex becomes one kind of tier-2 shape matcher, and
  terminal protection comes from tier 1, so `kProtectedLines` and `checkGomocupParseRules`' list
  are removed.
- `LineParser` and `chainParsers` stay as the adapter-facing seam (ADR-02); a shape set compiles
  into a `LineParser`, so applications that pass their own function still work.
- Cost: every info line now goes through the shape matcher; GRAM-06 measures parse time per line
  before and after on a recorded Rapfi stream.
- Work is split into GRAM-01..09, each M, build green after each.
