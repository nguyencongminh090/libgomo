---
id: AUD-22-request-unless
type: audit
size: M
status: active
owner: codex
created: 2026-12-13
supersedes: []
links: [WKR-16-request-unless-modifier, ADR-13-search-flags-request]
---
# Request step exclusions

## Context
ADR-13 calls for an optional exclusion using the existing request conditions.

## Decision
Append an optional condition to line, loop and block aggregates so existing initializers
retain their field order. Absence leaves the step eligible, while explicit `unless=always`
disables it. Evaluate both conditions before writing any output or marking a request field
as handled. Keep `limits=options` on its existing `when=` grammar per WKR-16 and reject
an exclusion there so it cannot be silently ignored.

## Status
active

## Supersedes
None.
