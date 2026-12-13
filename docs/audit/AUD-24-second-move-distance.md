---
id: AUD-24-second-move-distance
type: audit
size: M
status: active
owner: codex
created: 2026-12-14
supersedes: []
links: [WKR-17-second-move-distance, ADR-13-search-flags-request]
---
# Rapfi V3 search selection

## Context
Rapfi starts searching on both `BOARD` and `BEGIN`. A second search command after either
could produce an unrestricted answer before the requested search. ADR-13 shows a Black
exclusion on the multi-PV line, but White's distance command must also take precedence.

## Decision
Use the existing request distance and count only played moves. Check the side to move
and let the host decide which searches need a constraint. After validating the PV cap,
evaluate `multi_pv` against the effective search so both distance cases use one PV.
Reject an applicable distance if the script never emits its value.

The `explicit_search` condition lets one profile block serve both kinds of explicit
command. Load non-empty positions with `YXBOARD`, including positions with only walls.
An empty board needs only the explicit command after setup. Keep `BOARD` and `BEGIN`
for ordinary single-PV searches. All command names stay in the profile.

## Status
active

## Supersedes
None.
