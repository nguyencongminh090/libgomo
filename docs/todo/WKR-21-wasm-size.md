---
id: WKR-21-wasm-size
type: todo
size: M
status: done
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request, AUD-26-wasm-token-formatting, 2026-12-14-wasm-size]
planning: rapfi-search-flags
---
# Reduce the wasm bundle size

## Scope
Measure and cut gomo.wasm + glue + transport (574,506 B raw) toward 50 KB less; record the options tried in a note (`docs/notes/`).

## Don't
No behaviour change; no feature removal without the owner.

## Traps
Size flags (`-Oz -flto`) are already used (`docs/notes/2026-12-03-wasm-size.md`).

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-21"`); `harness-track WKR-21` lists them.

## Evidence
- `cmake --preset wasm && cmake --build --preset wasm && node scripts/check-wasm-size.mjs`
  passed. A clean rebuild gave the same 523,132 B total (498,151 wasm + 15,782 glue +
  9,199 transport), down 55,252 B from 5961564. The checker accepted 524,506 B
  and rejected 524,507 B and an empty artifact in a temporary directory.
- `node tests/wasm/replay_fixtures.mjs` passed all four fixtures and transport checks.
- A temporary wasm comparison against the old formatter matched every finite double
  across 100,000 bit patterns. Core dependencies and formatting checks passed.
- `ctest --preset default` reported 389 passed, 7 optional live skips and one
  unrelated Release compile failure in the C API test (BUILD-02).
- [Measurements](../notes/2026-12-14-wasm-size.md) and
  [formatting decision](../audit/AUD-26-wasm-token-formatting.md).

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
