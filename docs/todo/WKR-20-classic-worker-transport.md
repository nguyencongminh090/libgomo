---
id: WKR-20-classic-worker-transport
type: todo
size: M
status: done
owner: claude
created: 2026-12-13
supersedes: []
links: [rapfi-search-flags, ADR-13-search-flags-request]
planning: rapfi-search-flags
---
# Classic (non-module) build of the Worker transport

## Scope
Ship a classic-script build of `bindings/wasm/worker_transport.mjs` (no `export`, usable with `importScripts`) generated from the same source by a script, with a Node check that loads it as a classic script and replays a fixture.

## Don't
No behaviour change to the ESM file.

## Traps
gomoku-vn: stripping the two `export` keywords gives a valid classic script; keep one source of truth.

## Done-when
Acceptance lives in `docs/features.json` (`"todo": "WKR-20"`); `harness-track WKR-20` lists them.

## Evidence
- `node tests/wasm/replay_fixtures.mjs --classic` and the default ESM replay passed all
  four fixtures (79 detail blocks each) and transport checks.
- Chrome 158 loaded the generated script via `importScripts` in a classic Worker.
  Both bindings were available, line joining worked and `withCString` stayed private.
- Raw bundle totals were 523,259 B classic and 523,132 B ESM, both below 524,506 B.
  Smoke passed. See the [build instructions](../../bindings/wasm/README.md) and
  [generation decision](../audit/AUD-27-classic-worker-transport.md).

## Links
[ADR-13-search-flags-request](../adr/ADR-13-search-flags-request.md)
[planning](../../features/rapfi-search-flags/planning.md)
