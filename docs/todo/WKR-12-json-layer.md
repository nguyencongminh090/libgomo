---
id: WKR-12-json-layer
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings, ADR-12-json-c-api-and-worker-transport, AUD-19-json-layer-schema, 2026-12-03-json-size]
planning: language-bindings
---
# gomo_json writer and reader

## Scope
Add the `gomo_json` target: a hand-written writer and a small reader, the event/result schema with `schemaVersion`, round-trip tests, and a measured size at `-Oz` against the +0.5 MB budget.

## Don't
No third-party JSON library. No C API yet.

## Traps
Exceptions: check what the reader needs; the profile layer still uses `try`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
- Added the pure, thread-free, exception-free `gomo_json` (`gomo::json`) target linking `gomo::core`
  (`include/gomo/json/{error,writer,reader,schema,json}.hpp` and
  `src/json/{writer,reader,schema}.cpp`), exported in both threaded and thread-free CMake installs.
  Recorded schema and codec decisions in [AUD-19-json-layer-schema](../audit/AUD-19-json-layer-schema.md).
- `ctest --preset default -R 'wkr12_' --no-tests=error --output-on-failure`: 3/3 passed
  (`wkr12_codec`, `wkr12_events`, `wkr12_types`), covering RFC 8259 writer/reader, all 9
  `SearchEvent` kinds, `InfoEvent` derived `blackView` score/winrate helpers, `Rules`, `Position`,
  `BoardLayout`, `Limits`, `Capabilities`, `EngineInfo`, `ApiResult`, `Options`, `schemaVersion`
  validation, and error paths.
- `ctest --preset tsan -R 'wkr12_' --no-tests=error --output-on-failure`: 3/3 passed with no TSan
  warnings.
- `scripts/check-thread-free-deps.sh`: OK (thread-free install + consumer linking `gomo::json` +
  header/link check).
- Emscripten 6.0.10 `-Oz -flto` size check recorded in
  [2026-12-03-json-size](../notes/2026-12-03-json-size.md) (`f=$(ls docs/notes/*json-size*.md) &&
  grep -q 'Result' $f` passed): `adapter_plus_json` is 371.6 KB raw (172.4 KB gzip; +60.7 KB raw
  for all codecs) and the full profile-driven Worker C-API surface is 486.7 KB raw (216.7 KB gzip;
  +35.8 KB raw from `gomo_json`), both within the +0.5 MB raw budget; `gomo_json` + `gomo_core`
  also compiles cleanly with `-fno-exceptions -Werror`.
- Full `WKR-12-suite`: 387/387 CTest passed (including `build_release` at `-O3 -Werror`,
  `dist01_install_consumer`, `ctest_coverage`, `style_format`, `style_doc_comments`,
  `style_line_length`, 7 optional live skipped), `scripts/check-core-deps.sh` OK,
  `scripts/check-format.sh` OK, and `node scripts/harness/harness-check.mjs` passed with 0 findings.

## Links
[ADR-12-json-c-api-and-worker-transport](../adr/ADR-12-json-c-api-and-worker-transport.md)
[AUD-19-json-layer-schema](../audit/AUD-19-json-layer-schema.md)
[2026-12-03-json-size](../notes/2026-12-03-json-size.md)
