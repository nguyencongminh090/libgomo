---
id: language-bindings
type: planning
size: L
status: approved
owner: claude
created: 2026-11-29
supersedes: []
links: [single-thread-event-model, transport-block-write, engine-capabilities-options, info-event-side-to-move, profile-request-encoder]
---
# Bindings: JSON C API, WASM build, Web Worker transport

Size L: new public interfaces, a new toolchain (Emscripten), a JSON format.

## Goal
Use libgomo from a Web Worker: a stable, handle-based C API that speaks JSON (owner answer 6), an
Emscripten build (`gomo.wasm` + `gomo.js`), and a JS transport between libgomo and the Rapfi
module in the same Worker. Python bindings come later and are out of scope here.

## Non-goals
A struct ABI. Rewriting the library in another language. Server-side use. Python.

## Constraints
- Depends on `single-thread-event-model`, `transport-block-write`, `engine-capabilities-options`,
  `info-event-side-to-move` and `profile-request-encoder`; ship the C API after them so its shape
  does not churn.
- Spike (`docs/notes/2026-12-02-spike-wasm-size.md`): core+parse 86 KB, plus the Gomocup adapter
  351 KB raw / 160 KB gzip at `-Oz`; the C API and JSON layer are not in those numbers.
  gomoku-vn budget: about +0.5 MB raw including JSON.
- `-fno-exceptions` builds core and parse but not the profile layer (`try` in four files).
- Client output is advisory; the server validates moves (gomoku-vn decision 3).
- Names may still move (namespace renamed `pygomo` to `gomo`); consumers pin a commit.

## Options
JSON layer:
- **A. Hand-written writer and a small reader** inside a `gomo_json` target. Smallest size, we
  own the schema; more code to test.
- **B. nlohmann/json or similar.** Fast to write; size cost unmeasured and likely large.

C API shape (all strings UTF-8 JSON, one document per event or result; JSONL only for logs):
`gomo_create(profile_json) -> handle`, `gomo_destroy`, `gomo_set_rules(h, json)`,
`gomo_set_options(h, json)`, `gomo_start_search(h, position_json, limits_json)`,
`gomo_feed_line(h, line)` (engine output in), `gomo_tick(h, now_ms)` or a scheduler callback,
`gomo_stop(h)`, `gomo_capabilities(h)`, `gomo_set_sink(h, callback)`; every returned string is
owned by the library until the next call on that handle, or freed with `gomo_free`.
- **C. Events pushed** through one registered callback, called during `feed_line` and `tick` on
  the Worker's stack (single-thread model).
- **D. Events pulled** with `gomo_poll(h) -> json|null`. Easier to reason about in JS, one extra
  call per event.

Worker transport: a small JS class that joins a unit with `\n` and makes one `sendCommand` call
(`transport-block-write`), buffers the engine's printed lines and feeds them after the call
returns (`single-thread-event-model` option A), and owns `terminate()` on the single-thread build.

Event schema: versioned (`{"v":1,"type":"info",...}`), `sideToMove` and Black-view helpers on
every `info`, fields as in `search_event.hpp`.

## Decision
Approved by the owner 2026-12-02: A, C with D as a thin wrapper, and a spike in gomoku-vn (P3) that replays its golden fixtures through `gomo.wasm` before the API is frozen. The profile text is passed to `gomo_create` at runtime.

Resolved questions:
- First deliverable: a CMake preset producing `gomo.wasm` and its JS glue; an npm-style tarball comes later.
- The JSON schema carries an integer `schemaVersion`; while there is no release, a breaking change bumps it and the C API follows the same number.
- The JSON schema draft goes to gomoku-vn once these plannings are approved.

## Open questions
