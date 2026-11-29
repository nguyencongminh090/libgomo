---
id: single-thread-event-model
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# Single-thread (pump) event model and event delivery to the caller's thread

Size L: changes the Transport/adapter threading contract.

## Goal
- A documented single-thread mode: the host pumps lines into the adapter (WASM in a browser,
  game loops, JS event loops) instead of a reader thread calling it.
- A way to deliver events to the caller's thread (gomo-cli built `EventQueue` for this).

## Non-goals
Shipping a WASM build (see `language-bindings`).

## Constraints
Today `TransportListener::onLine` must come from a reader thread, and an adapter writes under its
write lock, so a transport that answers synchronously inside `writeLine` can deadlock.

## Options
## Decision
## Open questions
- Is "deliver on a later tick" a contract on Transport, or a helper decorator?
- Does `DeadlineEngine` get a timer abstraction instead of its own thread?
