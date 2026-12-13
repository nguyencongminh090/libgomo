---
id: WKR-22-json-search-schema
type: design
size: M
status: active
owner: codex
created: 2026-12-14
supersedes: []
links: [WKR-18-json-search-flags, ADR-13-search-flags-request]
---
# Search inputs in JSON schema v1

Pass the position as the first argument to `WorkerTransport.startSearch(position, limits)`.
The second argument is an optional limits object. In C, pass both objects as JSON strings to
`gomo_start_search(handle, position_json, limits_json)`, using `"{}"` for defaults.

```js
worker.startSearch({ width: 15, height: 15, moves: [] }, { multiPv: 3, maxDepth: 8 })
```

The limits object accepts `turnTimeMs`, `matchTimeMs`, `maxDepth`, `maxNodes` and these
optional integer fields. Each search starts with fresh defaults.

| Field | Minimum | Default | Meaning |
|---|---:|---:|---|
| `multiPv` | 1 | 1 | Principal variations requested, subject to the profile's `maxMultiPv`. |
| `minSecondMoveDistance` | 0 | 0 | Minimum Chebyshev distance between the first mover's first two stones. Zero disables the constraint. |

The host chooses when to request a distance. For example, use `{ minSecondMoveDistance: 4 }`
for a wall-game hint. Per ADR-13, a distance command takes precedence over multiple PVs.
The profile must implement that command. The bundled Rapfi V3 profile awaits WKR-17 for
distance enforcement. Passing the field alone does not enforce a move restriction.

Both flags must be signed 32-bit integers within the ranges above. Invalid flag values
return `{"schemaVersion":1,"ok":false,"code":"invalidValue","message":"..."}` before any
command is sent. Malformed JSON still returns `invalidJson`. A valid request can still
return `unsupported` when it exceeds the profile's PV cap.
