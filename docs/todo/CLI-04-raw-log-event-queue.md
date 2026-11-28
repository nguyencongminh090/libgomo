---
id: CLI-04-raw-log-event-queue
type: todo
size: M
status: backlog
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

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
