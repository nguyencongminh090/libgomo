---
id: WKR-15-search-request-multi-pv
type: todo
size: M
status: done
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request]
planning: rapfi-search-flags
---
# Per-search multi-PV in SearchRequest and the request script

## Scope
Add `SearchRequest::multiPv` (default 1, capped by `maxMultiPv`), placeholder `{multi_pv}` and condition `multi_pv` (> 1) in the request script. Add `request when=multi_pv line="YXNBEST {multi_pv}"` to `rapfi-v3.ext` and declare `maxMultiPv`. Reject or clamp a value above the declared cap with the existing error style.

## Don't
No `unless=` yet. No JSON change (WKR-18). No core protocol text.

## Traps
ADR-13. `rapfi-v3.ext` must declare `maxMultiPv` or the capability stays 0.

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-15"`); `harness-track WKR-15` lists them.

## Evidence
2026-12-13: `SearchRequest::multiPv` (default 1), condition `multi_pv`, placeholder `{multi_pv}` (allowed only under `when=multi_pv`). `encodeWith` refuses (`Unsupported`) `multiPv < 1`, above the declared `maxMultiPv` (undeclared = 1), or `> 1` with no `multi_pv` step; `gomocupRequestWithOptions` refuses `multiPv != 1`. `rapfi-v3.ext` declares `capabilities max_multi_pv=8` and `request when=multi_pv line="YXNBEST {multi_pv}"` (last step). Tests `wkr15_multi_pv` (4 cases). Full ctest 390/390, core-deps, format, harness-check clean.

Caveat for WKR-16: live Rapfi V3 shows `BOARD ... DONE` starts a search by itself, so `BOARD` + `YXNBEST n` would run two searches. `YXBOARD ... DONE` + `YXNBEST 3` gave 3 PVs in one search (checked by hand). WKR-16 must switch to `YXBOARD` and skip `BEGIN` with `unless=multi_pv`; marked `TODO(WKR-16)` in the profile. Not reachable from `GomocupEngine` yet: no setter feeds `multiPv` (WKR-18 / JSON path).

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
