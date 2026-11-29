---
id: AUD-10-gomocup-protocol-grammar
type: audit
size: M
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: [engine-profile, AUD-08-rapfi-extension-findings, ADR-02-extensible-engine-commands]
---
# Audit: the Gomocup protocol as a small typed language, and where libgomo models it
A non-bug decision or review. Immutable; supersede it with a new one.

## Context
Input for planning `engine-profile`: can user-defined commands and engine output be handled by
types and shapes instead of one hard rule per command? Sources: `src/parse/gomocup_parser.cpp`,
`src/parse/gtp_parser.cpp`, `src/gomocup/gomocup_encode.cpp`, `include/gomo/core/value.hpp`,
`include/gomo/core/command_port.hpp`, `apps/gomo-cli/core/extension_file.hpp`,
`apps/gomo-cli/wiring/gomocup_protocol.cpp`, AUD-08, YixinBoard `src/engine/gomocup_protocol.*`
and `protocol_extension.h`. Facts marked (unverified) come from protocol knowledge, not from a
source read in this audit.

## Decision
Findings, not a design decision; the design belongs to `engine-profile`.

### 1. Framing
- One message per text line; no length, escaping, message id or version.
- Rapfi reads its input by token (`std::cin >> cmd`, AUD-08), so unread arguments leak into the
  next command. Output is written by line.
- Mostly request/response, but diagnostic and info lines may interleave at any time.

### 2. Lexical units (token types)
Keyword (`START`, `YX*` vendor prefix), integer, count with K/M/G suffix (`1.23M`), range
(`10-12`), score as a sum type (eval or mate, `toScore`), coordinate `x,y` (0-based), label `H8`,
move with relative colour `x,y,c` (1 own, 2 opponent, 3 wall), rate/percentage, free text to the
end of the line, key="value" lists (ABOUT reply).

### 3. Command shapes (GUI to engine): four only
```
command ::= atom | call | setter | block
atom    ::= KEYWORD                         BEGIN, END, RESTART, ABOUT, YXSTOP, YXSHOWINFO
call    ::= KEYWORD arg+                    START 15, RECTSTART 15,20, TURN 7,7, YXNBEST 3
setter  ::= "INFO" key value                INFO timeout_turn 5000, INFO RULE 1
block   ::= KEYWORD NL (record NL)* "DONE"  BOARD, YXBOARD, SWAP2BOARD, YXANALZ
```
Every extension seen (Rapfi V2/V3, YixinBoard `.ptc`, gomo-cli extension file) fits these shapes.

### 4. Reply shapes (engine to GUI)
Terminal (move, `SWAP`), ack (`OK` after START, unverified here; YixinBoard's parser handles it),
diagnostic channels by prefix (`MESSAGE`, `ERROR`, `DEBUG`, `UNKNOWN`), a key-value sub-language
inside `MESSAGE` text (`depth 10-12 ev 34 n 1.2M pv ...`), engine-sent blocks (`INFO PV i` ...
`INFO PV DONE`, `INFO NUMPV n`, YixinBoard PROTO-09), property list (ABOUT), silence (successful
`INFO`). `INFO` is overloaded by direction: a setter from the GUI, a data stream from the engine.

### 5. Semantics
1. Each command is a function returning a sum type (move, swap, error, ack, nothing); with no id,
   a reply is matched to its command only by order and state.
2. Completion classes: void, one line, search (libgomo `Command` None / Until / Search).
3. Typestate: preconditions (`requires START first`), incremental (BEGIN/TURN) vs absolute (BOARD)
   position, hidden side effects (START clears walls and torus; a block replaces the wall set).
4. Context-sensitive output: `YXSHOWINFO` silences unknown commands; `SHOW_DETAIL` changes the
   output format.
5. Invariants: exactly one terminal answer per search, even when stopped; while thinking the
   engine ignores everything but STOP/YXSTOP/END (GomokuBoardSite `CLAUDE.md`).
6. `ERROR` is overloaded: fatal, per entry (YXANALZ), or non-fatal before a move (GOMO-04).
7. No capability negotiation: support is found by trying (ERROR, `Unknown Info Parameter`, or
   silence).

### 6. Where libgomo models these layers today
| Layer | Today | Gap |
|---|---|---|
| Token types | Private helpers per parser: Gomocup `split/trim/toInt/toCoord/toCount/toScore/...`, GTP `tokens/trimRight/toNumber/...`; `Value` in core; `ExtType` + `fieldValue` in gomo-cli | Four separate typings of the same units; none public or shared |
| Line shapes (output) | Hard if-chain in `parseGomocupLine`; regex rules in gomo-cli; a hard-coded `kProtectedLines` list guards built-in lines | Built-in and user rules are different mechanisms; precedence is code, not data |
| Frames (multi-line output) | None: `LineParser` is a function of one line | Engine blocks cannot be expressed |
| Command shapes (input) | `Command{name, args, block, terminator, completion}` | Close to the grammar; `setter` is not first class, encoders build strings by hand |
| Semantics | Closed `SearchEvent` variant, `isTerminal`, `CustomEvent` escape | Good; missing reply-to-command id and a semantic vocabulary for custom output |
| Seams | `Transport`, `LineParser`, `RequestEncoder`, `EnginePort`/`CommandPort` | Good: the layers above can be added behind them |

### 7. Limits of "types instead of rules"
Types and shapes let any unknown line parse into a structured, typed form, so nothing is lost and
no per-command C++ is needed. They cannot infer meaning the protocol does not carry: which line
ends a search, what an ERROR means, which mode changed the output format, or whether `15` is a
size or a count (a slot type depends on its shape). That meaning must be declared as data (the
profile), not inferred.

## Status
active

## Supersedes
none
