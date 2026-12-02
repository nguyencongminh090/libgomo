---
id: ADR-07-transport-write-lines
type: adr
size: L
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [transport-block-write, single-thread-event-model, profile-request-encoder, ADR-05-engine-profile]
---
# A multi-line block is written as one unit with `writeLines`
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
Rapfi's WASM `sendCommand` runs exactly one command per call; a `BOARD ... DONE` block split across
calls makes the engine exit. `Transport::writeLine` sends one line and rejects embedded newlines,
so a block is N calls today, and `RequestEncoder` returns a flat `std::vector<std::string>`, so the
adapter cannot tell which lines form a block. Planning `features/transport-block-write/planning.md`
was approved by the owner on 2026-12-02.

## Decision
1. **`Transport::writeLines(span<const string_view>)` (option A)** with a default implementation
   that loops `writeLine`. The process transport overrides it to take its write lock once; the
   Worker transport joins the lines with `\n` and makes one `sendCommand` call. `writeLine` still
   rejects embedded newlines.
2. **Profile-driven grouping (option C).** The profile names block heads (`BOARD`, `YXBOARD`,
   `SWAP2BOARD`, `YXBLOCK`) and the terminator (`DONE`); the adapter groups a flat script by that
   rule. A `Command` with `terminator` is already one unit. Encoders and old tests are unchanged.
3. **Atomic against `stop()`.** A unit is written under one write lock, as a script is today. In
   the single-thread Worker this is trivially true.
4. **Every YXBOARD unit carries its `x,y,3` wall lines** (AUD-08: a block without them clears the
   walls), see ADR-09.

## Consequences
- One new virtual on a public interface, defaulted, so existing transports and fakes keep working.
- A structured encoder output (`vector<Unit>`, option D) stays a possible later addition; allowing
  `\n` in `writeLine` (option B) is rejected because it silently turns rejected lines into accepted.
- No other known engine needs a unit that is not `DONE`-terminated; revisit if one appears.
