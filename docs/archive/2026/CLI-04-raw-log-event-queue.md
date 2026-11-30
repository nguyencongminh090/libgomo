---
id: CLI-04-raw-log-event-queue
type: todo
size: M
status: archived
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Raw-log Transport decorator and the UI event queue

## Scope
`RawLogTransport` (wiring) implements Transport and TransportListener: records each written line (>>) before the inner write and each received line (<<) before forwarding, classified by an injected LineParser; forwards onClosed with the inner exit status supplier. `EventQueue` (core): one mutex-protected queue of EngineEvent / RawLine / Closed with a generation number and a non-blocking wake callback; the ordering and locking rule written at the boundary (planning thread model). Doctest over StreamTransport; tsan.

## Don't
No session state machine yet. Do not modify library transports.

## Traps
The queue mutex is a leaf lock: call wake() after releasing it. Writes come from the UI, reader and watchdog threads.

## Done-when
Features `CLI-04-*` in `docs/features.json` (`harness-track CLI-04`).

## Evidence
2026-11-28. Implemented by an Opus subagent; checks re-run and the boundary code read by the
dispatcher. New `core/event_queue` (EventQueue, QueueItem = EngineEvent | RawLine | Closed,
Generation, LineKind) and `wiring/raw_log_transport` (RawLogTransport); `gomo_cli_engine` is now
STATIC. ctest `cli04_kind|queue|wake|gen|order|classify|close|threads`: 8/8 passed in the default
preset (full suite 143/143) and 8/8 under tsan with `--repeat until-fail:3`, no tsan report.
Style, deps, coverage and harness checks green.

Lock rules (header comments): the queue mutex is a leaf and wake runs after its unlock;
`writeLine` holds the decorator write mutex across the `>>` record and the inner write, so the
record order is the wire order; `onLine` records `<<` before forwarding; `onClosed` passes once
(atomic flag), pushes Closed, then forwards. Close the transport before destroying the decorator.

Decisions the planning did not settle: `core/event_queue.hpp` includes
`gomo/transport/transport.hpp` for CloseReason (allowed by check-cli-deps and the symbol map, but
the owner table says core includes only `gomo/core/*`). Sent lines get `LineKind::Sent` and are
never parsed; Swap, Pass, Resign show as BestMove. Wake is edge-triggered (push into an empty
queue); the UI must drain everything per wake. Refused writes are still recorded. A restart drops
the old stack's Closed through the generation filter. `gomo::cli::Closed` collides with the
planning's state name, so CLI-05 nests its states.

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
