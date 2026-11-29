---
id: protocol-grammar
type: planning
size: L
status: approved
owner: claude
created: 2026-11-29
supersedes: []
links: [AUD-10-gomocup-protocol-grammar, ADR-02-extensible-engine-commands, engine-profile]
---
# Protocol grammar: typed tokens, line shapes and frames as one parse layer

Size L: changes the public interface of `gomo::parse`, touches every adapter's parser and the
gomo-cli extension rules; needs an ADR beside ADR-02. Foundation of `engine-profile`.

## Goal
Parse engine text through layers that are data, not per-command code:
```
raw line -> lexer (typed tokens) -> shape match (keyword + typed slots)
         -> framing (open / body / close blocks) -> semantic mapping -> SearchEvent
```
1. **One public token layer**: Int, Count (K/M/G), Range, Score (eval | mate), Coord, Move
   (relative colour), Rate, Text (to end of line), KeyValue. Used by parsing and by encoding
   (format), and shared with `Value`.
2. **Line shapes as data**: a keyword or prefix plus typed slots, with explicit precedence. The
   built-in Gomocup rules are written with the same mechanism as user rules, so the hard-coded
   protected list (`kProtectedLines` in gomo-cli) is no longer needed.
3. **Framing**: a stateful layer for engine-sent blocks (open line, body lines, close line),
   in front of the semantic mapping.
4. **No silent loss**: a line no shape matches becomes a generic typed line (keyword plus typed
   tokens) instead of a plain-string `UnparsedEvent`.
5. **Symmetric commands**: the four command shapes of AUD-10 (atom, call, setter, block) built
   from the same token types; `setter` (`INFO key value`) becomes first class.

## Evidence
AUD-10 section 6: the same units are typed four times today (Gomocup parser helpers, GTP parser
helpers, `Value` in core, `ExtType`/`fieldValue` in gomo-cli), none public; built-in line rules are
an if-chain in `parseGomocupLine` while user rules are regexes in gomo-cli; `LineParser` is a
function of one line, so no multi-line block can be expressed.

## Non-goals
- Inferring meaning the protocol does not carry (which line ends a search, how severe an ERROR
  is, mode-dependent formats): that is declared in `engine-profile` (AUD-10 section 7).
- A general parser generator or a regex replacement for arbitrary text.
- Changing behaviour: every existing parser and adapter test keeps passing unchanged.

## Constraints
- Token and shape layers stay in the I/O-free part of the library (`scripts/check-core-deps.sh`);
  framing state lives per engine, read on the reader thread, never blocking.
- A shape must not turn a line that ends a search into a non-terminal event (ADR-02 rule).
- Incremental, build green after each todo (rule module-architecture): tokens first, then shapes,
  then framing, then moving the Gomocup parser, then GTP/KataGomo, then gomo-cli rules.
- Parsing cost stays per line and small: engines print thousands of info lines per second.

## Options
Rejected along the way (details under Decision): a text-syntax-only description (decides the
profile file format twice), nested shapes for key-value text, most-specific-first precedence,
a new `SearchEvent` alternative for the generic line, a lexer that keeps several readings.

## Decision
Proposed answers to the six questions (claude, 2026-11-29). The owner confirms them by approving
this planning; any answer can be overridden before that.

1. **Shape description: one data model, C++ builder first, text syntax later.** Shapes are plain
   data structs. A C++ builder API over them comes first and is what the built-in Gomocup, GTP and
   KataGomo rules use, so the model is dogfooded and checked by the compiler. A text pattern syntax
   is only a loader that produces the same structs; its form is decided with the profile file
   format in `engine-profile` (its first open question), not here, so the format is decided once.
2. **Key-value text is a `Record` slot type, not a nested shape.** Parameters: pair form
   (`key value`, `key=value`, `key="value"`), field separator (space, `|`, `, `), the known keys
   with their slot types, and unknown keys skipped (today's rule in `parseInfo`). Evidence: the
   three observed sub-languages are flat: `MESSAGE depth 10-12 ev 34 n 1.2M pv ...` (`parseInfo`),
   `MESSAGE Depth ... | ... | ...` with `(n)` rank tags (`parseNormalInfo`), and the ABOUT reply
   `name="...", version="..."` (gomo-cli `parseAboutLine`). Nesting would need a recursive matcher
   with no case that requires it.
3. **Precedence: fixed tiers, declaration order inside a tier.**
   1. Protocol-terminal shapes (move, `SWAP`, fatal `ERROR`): no user shape can claim these lines.
      This replaces gomo-cli's `kProtectedLines` list with a rule of the layer.
   2. User and profile shapes.
   3. Built-in non-terminal shapes (`MESSAGE` info, ABOUT).
   4. Generic typed line (fallback, never fails).
   Inside a tier the first match in declaration order wins. It keeps ADR-02's "custom parser first"
   (`chainParsers`) and its rule that a custom parser must not hide a terminal line. Most-specific-
   first was rejected: specificity of patterns with typed slots is hard to define and surprises
   authors.
4. **The generic line sits inside `UnparsedEvent`, not beside it.** `UnparsedEvent` keeps `line`
   and gains a `tokens` field (the best-effort typed reading). It is additive: `SearchEvent` stays
   the same closed variant (19 references to `UnparsedEvent` in `include/`, `src/`, `apps/` keep
   compiling), and the name stays true ("no shape matched"). The token types therefore live in the
   I/O-free core.
5. **The GTP reply envelope is a frame kind of this layer; correlation stays in the adapter.**
   The framing layer must express it (open: `=`/`?` header with optional id, body lines, close:
   blank line) as a test of its generality; `parseGtpResponseHeader` already exists in
   `gomo::parse`. Moving `GtpEngine` onto it is the GTP migration todo. Which command a reply
   belongs to, and Busy, stay adapter state; reply-to-command ids are `engine-profile`'s question.
6. **Ambiguity is resolved by the slot type; the lexer does not keep several readings.** The lexer
   only splits a line into lexemes (text spans) with the shape's separators; the matched shape's
   slot types convert them (`15` is Int in `START 15`, Count in `n 15`). For the generic fallback a
   fixed, documented guess order applies (Move `int,int,int`, Coord `int,int`, Int, Count with
   suffix, Double, else Text), and the result says it is a guess. Several readings per lexeme would
   cost time on every info line (Constraints) for no observed need.

## Open questions
