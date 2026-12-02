---
id: WKR-11-profile-request-template
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [profile-request-encoder, ADR-09-profile-request-encoding]
planning: profile-request-encoder
---
# Profile request template for Rapfi V3

## Scope
Describe the search script in the profile: ordered steps with conditions, rule table (`caro` to `INFO rule 8`), RECTSTART, walls (`x,y,3` in every block), portals, torus, and `rootExclusions` (`YXBLOCKRESET`, then `YXBLOCK`, then `DONE`; empty list writes no `YXBLOCK`). Keep `RequestEncoder` as the escape hatch.

## Don't
No rule logic in core. No first-move zones. Only Rapfi V3 in the first step.

## Traps
Depends on WKR-04 and WKR-09. AUD-08: `YXBLOCK` survives `START`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-09-profile-request-encoding](../adr/ADR-09-profile-request-encoding.md)
