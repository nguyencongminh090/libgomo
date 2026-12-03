---
id: AUD-21-wasm-preset-worker-transport
type: audit
size: M
status: active
owner: claude
created: 2026-12-03
supersedes: []
links: [WKR-14-wasm-preset-worker-transport, language-bindings, ADR-06-single-thread-pump-and-scheduler, ADR-07-transport-write-lines, ADR-12-json-c-api-and-worker-transport, AUD-20-c-api-surface, 2026-12-03-wasm-size]
---
# Emscripten `wasm` preset and JS `WorkerTransport`

## Context

WKR-14 delivers the first WebAssembly build of `libgomo` (`gomo.wasm` + `gomo.js`) and the JS
Worker transport connecting `gomo.wasm` to a Gomoku engine module (such as single-thread Rapfi
WASM) inside one Web Worker, verified by replaying the four gomoku-vn Rapfi V3 golden transcripts
in Node before the C API is frozen (ADR-12).

## Decision

- **Portable Emscripten toolchain wrapper (`cmake/emscripten-toolchain.cmake`):** locates
  `Emscripten.cmake` from `$ENV{EMSDK}`, `emcc` on `PATH`, or standard local SDK paths
  (`$HOME/emsdk`, `/opt/emsdk`, `/usr/share/emscripten`), so `cmake --preset wasm` works without
  hardcoding a user path in `CMakePresets.json`.
- **CMake `wasm` preset and `gomo_wasm` target (`GOMO_BUILD_WASM=ON`):** builds `build/wasm/gomo.wasm`
  and `build/wasm/gomo.js` using `MinSizeRel` with `CMAKE_CXX_FLAGS_MINSIZEREL="-Oz -flto -DNDEBUG"`
  (avoiding CMake's default `-Os` overriding `-Oz`), `GOMO_ENABLE_THREADS=OFF`, and
  `GOMO_WARNINGS_AS_ERRORS=ON`. Links `src/wasm/gomo_wasm.cpp` against `gomo::c` with `--no-entry`,
  `-sMODULARIZE=1`, `-sEXPORT_NAME=createGomoModule`, `-sENVIRONMENT=web,worker,node`,
  `-sALLOW_MEMORY_GROWTH=1`, `-sALLOW_TABLE_GROWTH=1`, `-sFILESYSTEM=0`, `-sNO_EXIT_RUNTIME=1`,
  exporting all 20 `gomo_*` symbols plus `_malloc`/`_free` and runtime helpers
  (`UTF8ToString`, `stringToUTF8`, `lengthBytesUTF8`, `addFunction`, `removeFunction`).
- **JS Worker transport (`bindings/wasm/worker_transport.mjs`):**
  - Registers a single Emscripten writer callback (`gomo_set_writer`) so `sendCommand` failures
    propagate cleanly as `transportFailed` instead of leaving the engine `Busy`.
  - Joins any unit with `'\n'` (`joinUnit`) and invokes `sendCommand(unit)` once per unit
    (ADR-07), preserving `BOARD ... DONE` and `YXBLOCK ... DONE` blocks.
  - Buffers engine output lines arriving via `onEngineLine()` while `sendCommand` is on the JS
    stack (single-thread WASM engines print synchronously inside `sendCommand`) and drains them
    into `gomo_feed_line()` after `sendCommand` returns (ADR-06 pump), dispatching parsed JSON
    events via `gomo_poll()` so JS listener exceptions cannot unwind across WASM frames.
  - Exposes `terminate()` for single-thread engine builds (`capabilities().canStop === false`):
    discards pending lines, calls the host `terminate` hook, and reports transport EOF via
    `gomo_feed_closed()`.
- **Replay verification (`tests/wasm/replay_fixtures.mjs`):** replays all four gomoku-vn Rapfi V3
  fixtures (`error-and-block.txt`, `mate-black-to-move.txt`, `wall-portal-style1.txt`,
  `white-to-move.txt`, 79 detail blocks total) through `gomo.wasm` + `WorkerTransport` in Node,
  verifying deep JSON equality (including `blackView` score flipping on white-to-move and `mateIn`),
  unit grouping (`BOARD`, `YXBLOCK`), synchronous-print buffering, deadline `tick()`, single-thread
  `terminate()`, invalid profile error reporting, and direct push-sink (`gomo_set_sink`) delivery.

## Status

active

## Supersedes

none
