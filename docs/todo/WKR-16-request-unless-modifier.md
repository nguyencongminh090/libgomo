---
id: WKR-16-request-unless-modifier
type: todo
size: M
status: done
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
- WKR-16-unless-loader passed `ctest --preset default -R 'wkr16_' --no-tests=error --output-on-failure`
  (5 cases, 16 assertions). gomo-cli reported the unknown condition name on line 2 of a bad profile.
- Debug build passed. The other 388 CTest entries outside Release and dist01_install_consumer
  had zero failures and seven optional live skips. Core and thread-free dependency checks,
  format, doc comments, line length and harness passed. See AUD-22.

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
