---
id: protocol-grammar
type: planning
size: L
status: draft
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
## Decision
## Open questions
- Shape description: a C++ builder API, a text pattern syntax (e.g. `MESSAGE depth:Range ev:Score
  ...`), or both? The text form is what `engine-profile` files would use.
- How does a KeyValue sub-language inside free text (`MESSAGE depth 10-12 ev 34 ...`) fit:
  a slot type of its own, or a nested shape?
- Precedence: first match in declaration order, most specific first, or explicit priority?
- Does the generic typed line replace `UnparsedEvent`, or sit beside it (API compatibility)?
- GTP has a reply header (`=`/`?` with optional id) around body lines: is that a frame of this
  layer or stays in the GTP adapter?
- Ambiguous tokens (`15`: Int or Count; `7,7`: Coord or Text): resolved only by the slot type of
  the matched shape, or does the lexer keep several readings?
