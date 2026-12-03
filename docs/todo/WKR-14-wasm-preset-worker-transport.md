---
id: WKR-14-wasm-preset-worker-transport
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings, ADR-12-json-c-api-and-worker-transport, AUD-21-wasm-preset-worker-transport, 2026-12-03-wasm-size]
planning: language-bindings
---
# Emscripten preset and Worker transport

## Scope
Add a CMake preset that builds `gomo.wasm` and its JS glue, and the JS Worker transport (joins a unit with `\n`, one `sendCommand` per unit, buffers printed lines and feeds them after the call, `terminate()` on the single-thread build). Replay the gomoku-vn golden fixtures through it.

## Don't
No npm tarball yet. No Python.

## Traps
Depends on WKR-13. Exceptions: the profile layer needs them or a change first (ADR-12).

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
- Added Emscripten toolchain resolver (`cmake/emscripten-toolchain.cmake`), CMake `wasm` preset
  (`CMakePresets.json`), `GOMO_BUILD_WASM` / `gomo_wasm` target (`CMakeLists.txt`,
  `src/wasm/gomo_wasm.cpp`), and JS Worker transport (`bindings/wasm/worker_transport.mjs`).
  Recorded design decisions in [AUD-21-wasm-preset-worker-transport](../audit/AUD-21-wasm-preset-worker-transport.md).
- `WKR-14-build`: `cmake --preset wasm && cmake --build --preset wasm && test -f build/wasm/gomo.wasm`
  succeeded with 0 compiler/linker warnings (Emscripten 6.0.10, `-Oz -flto -DNDEBUG`,
  `GOMO_ENABLE_THREADS=OFF`, `GOMO_WARNINGS_AS_ERRORS=ON`). Sizes recorded in
  [2026-12-03-wasm-size](../notes/2026-12-03-wasm-size.md): `build/wasm/gomo.wasm` is 549,617 B
  (536.7 KiB raw / 234.8 KiB gzip -9) and `build/wasm/gomo.js` is 15,782 B (15.4 KiB raw / 5.2 KiB
  gzip -9).
- `WKR-14-replay`: `node tests/wasm/replay_fixtures.mjs` passed all four gomoku-vn Rapfi V3 golden
  fixtures (`error-and-block.txt`: 5 blocks, `mate-black-to-move.txt`: 25 blocks,
  `wall-portal-style1.txt`: 27 blocks, `white-to-move.txt`: 22 blocks; 79 detail blocks + 79
  summary info events total), verifying exact v1 JSON events, `blackView` score flipping on
  white-to-move, `mateIn`, ADR-07 unit grouping (`BOARD ... DONE`, `YXBLOCK ... DONE`), ADR-06
  synchronous-print buffering inside `sendCommand`, deadline `tick()`, single-thread `terminate()`,
  invalid-profile error reporting, and direct `gomo_set_sink` push callbacks.
- `WKR-14-suite`: 389/389 CTest passed (including `build_release` at `-O3 -Werror`,
  `dist01_install_consumer`, `style_format`, `style_doc_comments`, `style_line_length`,
  `ctest_coverage`, 7 optional live skipped), `scripts/check-core-deps.sh` OK,
  `scripts/check-format.sh` OK, `scripts/check-thread-free-deps.sh` OK, and
  `node scripts/harness/harness-check.mjs` passed with 0 findings.

## Links
[ADR-12-json-c-api-and-worker-transport](../adr/ADR-12-json-c-api-and-worker-transport.md)
[AUD-21-wasm-preset-worker-transport](../audit/AUD-21-wasm-preset-worker-transport.md)
[2026-12-03-wasm-size](../notes/2026-12-03-wasm-size.md)
