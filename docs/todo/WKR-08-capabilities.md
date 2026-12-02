---
id: WKR-08-capabilities
type: todo
size: M
status: done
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
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
- Core types `Capabilities`, `StopResult` (`include/gomo/core/capabilities.hpp`) and `EngineInfo` (`include/gomo/core/engine_info.hpp`); defaulted virtuals `EnginePort::capabilities()`, `EnginePort::requestStop()`, `EnginePort::engineInfo()` (no pure virtual added).
- Profile `CapabilitiesPatch` and `capabilities` loader head (`can_stop`, `blocks_host`, `enforceable_deadline`, `rectangular`, `max_multi_pv`, `analysis`) with layering and adapter-default resolution (`gomocupProfileCapabilities`); `parse::parseGomocupAbout` for ABOUT replies.
- Wired into `GomocupEngine`, `GtpEngine` (default `canStop=false`, `name`/`version` replies), `KataGomoEngine` (default `canStop=false`), and `DeadlineEngine` forwarding; no engine probing.
- Fixed race in `tests/profile/wkr08_capabilities_test.cpp` (`SyncSink::wait` now waits for a terminal event during the `fake_gomocup --think` search and reads events via a locked snapshot instead of waking on the initial `InfoEvent`).
- Verified (2026-12-02): `ctest --preset default -R 'wkr08_' --repeat until-fail:20 --no-tests=error` (20/20 pass), `ctest --preset tsan -R 'wkr08_' --repeat until-fail:10` (10/10 pass), full `WKR-08-suite` (`cmake --preset default && cmake --build --preset default && ctest --preset default --output-on-failure`: 372/372 pass including `build_release` and `dist01_install_consumer`, 7 live skipped), `scripts/check-core-deps.sh` (OK), `scripts/check-format.sh` (OK), `scripts/check-doc-comments.sh` (OK), `scripts/check-line-length.sh` (OK), `node scripts/harness/harness-check.mjs` (0 errors).

## Links
[ADR-08-engine-capabilities-and-options](../adr/ADR-08-engine-capabilities-and-options.md)
