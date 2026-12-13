---
id: AUD-25-rapfi-fatal-style-margin
type: audit
size: M
status: active
owner: codex
created: 2026-12-14
supersedes: []
links: [WKR-19-rapfi-fatal-style-margin, AUD-17-profile-fatal-desync]
---
# Rapfi V3 errors and style margin

## Context
Rapfi V3 rejects invalid settings with an explicit ERROR line. A host can receive
that reply between searches, when there is no search event to observe.

## Decision
Opt the V3 profile into the existing fatal matcher for every explicit ERROR.
Hosts check `state()` after processing idle output. Other profiles keep their own
error policies.

Declare `styleMargin` as an integer from 0 through 6000, default 60, following
Rapfi V3's `docs/protocol-style.md` and `search/searchcommon.h`. The local V3
binary accepted 0, 60 and 6000 and rejected -1 and 6001. Profile validation
keeps invalid values off the wire so they cannot trigger a fatal reply.

## Status
active

## Supersedes
None.
