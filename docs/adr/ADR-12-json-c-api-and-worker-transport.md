---
id: ADR-12-json-c-api-and-worker-transport
type: adr
size: L
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings, single-thread-event-model, transport-block-write, engine-capabilities-options, info-event-side-to-move, profile-request-encoder, ADR-06-single-thread-pump-and-scheduler, ADR-07-transport-write-lines, ADR-08-engine-capabilities-and-options, ADR-10-info-event-side-to-move]
---
# A handle-based JSON C API and a Worker transport
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
gomoku-vn runs libgomo and the Rapfi module in one Web Worker. A struct ABI would churn with the
library and does not suit JavaScript. The spike (`docs/notes/2026-12-02-spike-wasm-size.md`)
measured core+parse at 86 KB and, with the Gomocup adapter, 351 KB raw / 160 KB gzip at `-Oz`; the
C API and JSON layer are not included, and gomoku-vn's budget is about +0.5 MB raw including JSON.
Planning `features/language-bindings/planning.md` was approved by the owner on 2026-12-02.

## Decision
1. **JSON layer: hand-written writer and a small reader in a `gomo_json` target (option A).**
   nlohmann/json is rejected for its unmeasured size.
2. **C API shape.** All strings are UTF-8 JSON, one document per event or result. Calls:
   `gomo_create(profile_text)`, `gomo_destroy`, `gomo_set_rules`, `gomo_set_options`,
   `gomo_start_search(h, position_json, limits_json)`, `gomo_feed_line`, `gomo_tick` or a scheduler
   callback, `gomo_stop`, `gomo_capabilities`, `gomo_set_sink`. A returned string is owned by the
   library until the next call on that handle, or freed with `gomo_free`. The profile text is
   passed to `gomo_create` at runtime.
3. **Events are pushed through one registered callback (option C)**, called during `feed_line` and
   `tick` on the Worker's stack, with `gomo_poll(h) -> json|null` (option D) as a thin wrapper.
4. **Worker transport** is a small JS class: it joins a unit with `\n` and makes one `sendCommand`
   call (ADR-07), buffers the engine's printed lines and feeds them after the call returns (ADR-06
   pump), and owns `terminate()` on the single-thread build.
5. **Schema.** Events are versioned documents with an integer `schemaVersion`, `sideToMove` and
   Black-view helpers on every `info` (ADR-10), fields as in `search_event.hpp`. While the library
   has no release, a breaking change bumps `schemaVersion` and the C API follows the same number.
6. **Order and proof.** The C API ships after ADR-06 to ADR-10 so its shape does not churn, and a
   spike in gomoku-vn (P3) replays its golden fixtures through `gomo.wasm` before the API is frozen.
   The JSON schema draft goes to gomoku-vn first.
7. **First deliverable:** a CMake preset producing `gomo.wasm` and its JS glue; an npm-style
   tarball comes later. Python bindings are out of scope.

## Consequences
- A new public interface (C ABI plus JSON schema) and a new toolchain (Emscripten); consumers pin a
  commit because names may still move.
- `-fno-exceptions` builds core and parse but not the profile layer (`try` in four files); the WASM
  build keeps exceptions or the profile layer is changed first.
- Client output is advisory; the server validates moves (gomoku-vn decision 3).
- Rewriting in another language, a struct ABI and server-side use are not goals.
