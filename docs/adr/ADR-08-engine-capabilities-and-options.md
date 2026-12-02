---
id: ADR-08-engine-capabilities-and-options
type: adr
size: L
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-capabilities-options, single-thread-event-model, profile-request-encoder, ADR-05-engine-profile, ADR-06-single-thread-pump-and-scheduler]
---
# Capabilities, typed options and a fatal desync state come from the profile
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
An application cannot learn before a search whether the engine can stop, whether a search blocks
the host, or which options exist. `stop()` is "harmless" when it cannot interrupt, so a timer built
on it can silently never fire. Engine settings travel in the free map `Rules::extensions`, the
Limits-to-options mapping is code in `defaultGomocupRequest`, and `ERROR Unknown command: <n>`
(the command stream is out of sync) is a non-terminal `MessageEvent`, so the search waits for the
deadline. Planning `features/engine-capabilities-options/planning.md` was approved by the owner on
2026-12-02.

## Decision
1. **Capabilities are declared in the profile (option A)** and read through
   `EnginePort::capabilities()`, a defaulted virtual returning an all-unknown `Capabilities{}`:
   `canStop`, `blocksHost`, `enforceableDeadline`, rectangular boards, multi-PV with a maximum,
   analysis command. An adapter may supply defaults when a profile omits them (GTP, KataGomo:
   `canStop=false`). Engine builds are separate profiles: multi-thread `canStop=true`,
   `blocksHost=false`; single-thread `canStop=false`, `blocksHost=true`. The library never probes.
   `requestStop()` returns `Sent | Unsupported`; `stop()` keeps its signature.
2. **`OptionSchema` in the profile and `setOption(name, Value)` (option C)**, validated against type
   and range and encoded by the profile's setter template (`INFO <key> <value>`, `YXNBEST <n>`).
   PV count is a standard option name with a capability bit. `Limits` map to engine options through
   the profile (`turnTime` to `timeout_turn`, `matchTime` to `timeout_match`, `maxDepth` to
   `max_depth`, `maxNodes` to `max_node`). `Rules::extensions` stays for rule-like entries until
   ADR-09 maps them. A `multiPv` field on `Limits` (option D) is rejected.
3. **Option while a search runs:** refused with `Busy`; nothing is queued silently.
4. **Fatal desync (option E).** The profile declares fatal error patterns (`ERROR Unknown
   command*`); the adapter ends the search with an `ErrorEvent`, enters `Desynced` and answers
   `NotReady` until the transport is replaced. It is entered only for an explicit ERROR line; a V3
   command-drop race is reported through `Busy` and the search timeout.
5. **Ownership.** Profile files belong to the integrator (gomoku-vn passes the text to
   `gomo_create`); the library ships examples only. Respawn policy is the application's.

## Consequences
- New public core types (`Capabilities`, `OptionSchema`, `EngineInfo`) and a new `option` head in
  the profile syntax (ADR-05 left room for it). Core stays protocol-neutral.
- The Limits-to-options table moves from code to profile data; the single-thread build, where the
  engine enforces its own limits, is configured the same way as the multi-thread one.
- The adapter gains a `Desynced` state; GOMO-04's non-terminal ERROR rule stays for every pattern
  the profile does not mark fatal.
