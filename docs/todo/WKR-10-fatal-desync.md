---
id: WKR-10-fatal-desync
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-capabilities-options, ADR-08-engine-capabilities-and-options]
planning: engine-capabilities-options
---
# Fatal error patterns and the Desynced state

## Scope
Add profile fatal error patterns (`ERROR Unknown command*`). A match ends the search with an `ErrorEvent`, sets `Desynced`, and later searches answer `NotReady` until the transport is replaced.

## Don't
Do not change the GOMO-04 rule for lines the profile does not mark fatal.

## Traps
Depends on WKR-08. Only the explicit ERROR line enters `Desynced`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-08-engine-capabilities-and-options](../adr/ADR-08-engine-capabilities-and-options.md)
