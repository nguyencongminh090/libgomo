---
id: WKR-16-request-unless-modifier
type: todo
size: M
status: active
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request]
planning: rapfi-search-flags
---
# unless= modifier on request steps

## Scope
Add `unless=<condition>` to `LineStep`, block and loop steps in `gomo_profile`: a step runs when its `when` holds and its `unless` does not. Loader, validation (unknown condition), docs in `loader.hpp` and `docs/design/engine-profile.md`.

## Don't
No new conditions beyond what exists. No Rapfi profile change.

## Traps
Keep `when=` default `Always` so old profiles parse the same.

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-16"`); `harness-track WKR-16` lists them.

## Evidence
- WKR-16-unless-semantics passed the prescribed CTest command (3 cases, 11 assertions).
  With a temporary profile, gomo-cli sent BEGIN on an empty board and a complete BOARD
  block without BEGIN after play h8. The fake engine returned h8 and i8 respectively.

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
