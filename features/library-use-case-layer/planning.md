---
id: library-use-case-layer
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# Library layer for common use cases (analysis, protocol commands, game loop)

Size L: moves code across the app/library boundary and adds public interfaces.

## Goal
What both gomo-cli and GomokuBoardSite had to build on top of the raw `SearchEvent` stream moves
into the library:
- `ProtocolCommands` (analyze, about, nudge, error-reply classification), today in
  `apps/gomo-cli/core/protocol.hpp`;
- an analysis aggregator: folds InfoEvents into one current snapshot (multi-PV, best line, score
  per depth); gomo-cli `view_models`, the site's `InfoCollector`;
- a game loop helper: human vs engine, engine vs engine, engine moves when it is its turn.

Evidence from YixinBoard (`Rapfi_modif/June4/YixinBoard`, the owner's earlier GUI): its
`GomocupProtocol` (`src/engine/gomocup_protocol.h`) keeps a "round" model (PROTO-09) that merges
the `INFO PV` stream and ranked `MESSAGE` lines into one PV list, drops stale rows only after a
whole round, and shrinks on `INFO NUMPV`. That is a third hand-written aggregator, after gomo-cli
`view_models` and the site's `InfoCollector`. Its `EngineController::sendOrDefer` also queues a new
command behind an aborted search's trailing move, which the adapters already do internally.

## Non-goals
UI, rendering, persistence of games.

## Constraints
Protocol-neutral parts stay free of I/O and threads. gomo-cli is migrated, not duplicated.

## Options
## Decision
## Open questions
- Which module owns ProtocolCommands: each protocol target, or a new `gomo::session` target?
- Does the game loop own the clock and time controls, or only turn order?
- The aggregator: when does a round end and a stale PV row drop (repeat of an index, a count
  line like `INFO NUMPV`, a new depth)? YixinBoard's PROTO-09 rules are one answer to compare.
