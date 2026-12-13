---
id: handoff
type: handoff
size: S
status: active
owner: codex
created: 2026-11-30
supersedes: []
links: [WKR-21-wasm-size, WKR-20-classic-worker-transport, BUILD-02-release-search-request]
---
# Handoff

## Doing now
WKR-21 is done. The clean Worker bundle measures 523,132 B, with 1,374 B to spare.

## Next step
WKR-20 remains in the backlog. Recheck bundle size after Worker changes.

## Uncertain
BUILD-02 tracks whether GCC 15's Release warning in the C API test is a false positive.

## Blockers
The native Release build fails on that warning. Worker replay and size checks pass.
