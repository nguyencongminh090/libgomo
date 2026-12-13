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
for a wall-game hint. With a positive distance, Rapfi V3 sends `YXOPPDIST` on White's turn
after one stone and `YXPLAYSELF` on Black's turn after two stones. Walls do not count.
In either case the distance command takes precedence over `multiPv` and the search returns
a single PV. Other positions keep the requested PV count. Leave the distance at zero for
unrestricted analysis.

Both flags must be signed 32-bit integers within the ranges above. Invalid flag values
return `{"schemaVersion":1,"ok":false,"code":"invalidValue","message":"..."}` before any
command is sent. Malformed JSON still returns `invalidJson`. A valid request can still
return `unsupported` when it exceeds the profile's PV cap.
