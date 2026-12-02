---
id: WKR-08-capabilities
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-capabilities-options, ADR-08-engine-capabilities-and-options]
planning: engine-capabilities-options
---
# Capabilities declared in the profile

## Scope
Add `Capabilities` (`canStop`, `blocksHost`, `enforceableDeadline`, rectangular boards, multi-PV max, analysis command), a profile head to declare them, `EnginePort::capabilities()` as a defaulted virtual, `requestStop() -> Sent | Unsupported`, and `EngineInfo` from the identification reply. GTP/KataGomo defaults `canStop=false`.

## Don't
No probing of the engine. No option schema yet.

## Traps
Do not add a pure virtual to `EnginePort`.

## Done-when
Features are added to `docs/features.json` by the owner when this todo becomes active.

## Evidence

## Links
[ADR-08-engine-capabilities-and-options](../adr/ADR-08-engine-capabilities-and-options.md)
