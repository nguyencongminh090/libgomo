---
id: WKR-15-search-request-multi-pv
type: todo
size: M
status: backlog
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

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
