---
id: WKR-13-c-api
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings, ADR-12-json-c-api-and-worker-transport, AUD-20-c-api-surface]
planning: language-bindings
---
# Handle-based JSON C API

## Scope
Add the C API (`gomo_create`, `gomo_destroy`, `gomo_set_rules`, `gomo_set_options`, `gomo_start_search`, `gomo_feed_line`, `gomo_tick`, `gomo_stop`, `gomo_capabilities`, `gomo_set_sink`, `gomo_poll`, `gomo_free`) with a native test that drives a Gomocup fake through it.

## Don't
No struct ABI. Do not freeze before the gomoku-vn P3 replay.

## Traps
Depends on WKR-01 to WKR-12. Send the schema draft to gomoku-vn first.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
- Added the handle-based JSON C API target `gomo_c` (`gomo::c`) with pure ISO C11 header
  `include/gomo/c/gomo.h` and `src/c/gomo_c.cpp`, exported in both threaded and thread-free
  (`GOMO_ENABLE_THREADS=OFF`) CMake installs. Recorded surface and lifecycle decisions in
  [AUD-20-c-api-surface](../audit/AUD-20-c-api-surface.md).
- Pure C11 header check (`gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -Iinclude -x c`): passed.
- `ctest --preset default -R 'wkr13_' --no-tests=error --output-on-failure`: 2/2 passed
  (`wkr13_drive`, `wkr13_bad_input`), covering push sink/writer with `rapfi-v3.ext`,
  white-to-move `blackView` conversion, pull mode (`gomo_poll`/`gomo_poll_command`),
  `gomo_engine_info`, `gomo_capabilities`, string lifetime across handles and `gomo_free`,
  `gomo_stop` (supported and unsupported), `gomo_tick` deadlines, synchronous re-entrant
  writer/sink, driving the real `fake_gomocup` process through the C API, null handles, invalid
  JSON/profiles, calls during search (`busy`), failing writer (`transportFailed`), fatal desync
  (`desynced`/`notReady`), EOF close, and safe `gomo_destroy` mid-search.
- `ctest --preset tsan -R 'wkr13_' --no-tests=error --output-on-failure`: 2/2 passed with no TSan
  warnings.
- `scripts/check-thread-free-deps.sh`: OK (thread-free install + consumer linking `gomo::c` +
  header/link check).
- Full `WKR-13-suite`: 389/389 CTest passed (including `build_release` at `-O3 -Werror`,
  `dist01_install_consumer`, `ctest_coverage`, `style_format`, `style_doc_comments`,
  `style_line_length`, 7 optional live skipped), `scripts/check-core-deps.sh` OK,
  `scripts/check-format.sh` OK, and `node scripts/harness/harness-check.mjs` passed with 0 findings.

## Links
[ADR-12-json-c-api-and-worker-transport](../adr/ADR-12-json-c-api-and-worker-transport.md)
[AUD-20-c-api-surface](../audit/AUD-20-c-api-surface.md)
