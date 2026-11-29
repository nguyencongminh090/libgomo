---
id: engine-lifecycle
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# Engine lifecycle: restart, health check, instance pool

Size L: moves restart logic from the app into the library and adds public interfaces.

## Goal
- Restart a crashed or stuck engine and restore its rules and settings (today in gomo-cli).
- A health check (does the engine still answer?).
- Several engine instances in parallel (analysis pool, engine vs engine).

## Non-goals
Distributed or remote engines.

## Constraints
Teardown order of transport, adapter and sinks stays as documented (gomo-cli planning "Teardown").

## Options
## Decision
## Open questions
- Who owns the restart policy (retries, backoff): the library or the caller?
