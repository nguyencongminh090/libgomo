---
id: transport-block-write
type: planning
size: L
status: draft
owner: claude
created: 2026-12-02
supersedes: []
links: [single-thread-event-model, extensible-engine-commands, profile-request-encoder]
---
# Writing a multi-line block as one unit

Size L: changes the public `Transport` interface and the encoder contract.

## Goal
A `BOARD ... DONE` or `YXBOARD ... DONE` block reaches the engine as one unit. Rapfi's WASM
`sendCommand` runs exactly one command per call; a block split across calls makes the engine exit
(gomoku-vn feedback). Native engines read a stream and do not care.

## Non-goals
Reading frames from the engine (already `parse::Framer`, ADR-05). Making the engine accept split
blocks. Changing how lines are counted on the receive side.

## Constraints
- `Transport::writeLine` sends one line and rejects embedded newlines (`InvalidLine`), so a block
  is N calls today. The adapter already writes a whole script under `writeMutex_`.
- `RequestEncoder` returns a flat `std::vector<std::string>` (`search_request.hpp`); the adapter
  cannot tell which lines form a block.
- `Command` has `block` and `terminator`, so command blocks are known to the library.
- AUD-08: Rapfi V3 drops a command (and reads its arguments as commands) if the block is
  interrupted; a board block without `x,y,3` lines clears walls.
- Existing transports and test fakes must keep working unchanged.

## Options
Transport surface:
- **A. `writeLines(span<const string_view>)`** with a default that loops `writeLine`. The process
  transport overrides it to hold its write lock once; the Worker transport joins with `\n` and
  makes one `sendCommand` call.
- **B. Allow `\n` inside `writeLine`** and let transports split. Silent behaviour change; rejected
  lines become accepted. Not recommended.

Which lines form a unit:
- **C. Profile-driven grouping.** The profile names block heads (`BOARD`, `YXBOARD`, `SWAP2BOARD`,
  `YXBLOCK`) and the terminator (`DONE`); the adapter groups a flat script by that rule, and a
  `Command` with `terminator` is already one unit. Encoders and old tests are unchanged.
- **D. Structured encoder output** (`vector<Unit>`). Explicit, but a second encoder type and a
  breaking change for every custom encoder.

## Decision
Proposed, not decided: **A + C**; D stays a possible later addition. Every YXBOARD unit written by
the default path carries its `x,y,3` wall lines (see `profile-request-encoder`).

## Open questions
- Is `writeLines` the right name, or `writeUnit`?
- Should units be atomic against `stop()` (one write lock for the unit, as today) in the Worker,
  where the question is moot because everything is one thread?
- Does any other known engine need a unit that is not a `DONE`-terminated block?
