---
id: AUD-23-json-search-flags
type: audit
size: M
status: active
owner: codex
created: 2026-12-14
supersedes: []
links: [WKR-18-json-search-flags, ADR-13-search-flags-request]
---
# Per-search flags in the v1 limits object

## Context
The C and Worker APIs already take a position and a limits document. The deadline wrapper
forwards resource limits. The Gomocup adapter builds the request using its stored rules
and root exclusions. WKR-17 has yet to implement the distance commands.

## Decision
Keep the position independent of search intent. Decode flags alongside resource limits
in the second argument. Share the resource decoder with readLimits to preserve legacy
errors. Invalid flags return invalidValue before the deadline or transport sees a search.

Each single-thread C handle replaces the flags on every start and applies them synchronously
at the profile encoder boundary before any writer callbacks. This preserves the existing
EnginePort signature and lets the adapter retain ownership of rules and exclusions.
A handle without a request encoder rejects non-default flags. WKR-18 supplies the distance
member from ADR-13 so the profile work in WKR-17 can consume it.

## Status
active

## Supersedes
None.
