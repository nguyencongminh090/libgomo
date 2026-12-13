---
id: BUILD-02-release-search-request
type: todo
size: M
status: done
owner: codex
created: 2026-12-14
supersedes: []
links: [BUILD-01-release-maybe-uninitialized]
---
# Investigate GCC 15 Release warning in the C API search request test

## Scope
Investigate the possible uninitialized Rules extensions map in
`tests/c/wkr13_c_api_test.cpp:621` and restore the Release build.

## Don't
Keep warnings as errors and preserve test coverage.

## Done-when
The BUILD-02 feature in `docs/features.json` passes with warnings treated as errors.

## Evidence
During WKR-21, GCC 15 reported `-Werror=maybe-uninitialized` compiling the
C API test at -O3. The test source, headers and build definitions match 5961564.

2026-12-14 — Reproduced at line 621 with the Release compile command (GCC 15.2,
`-O3 -Werror`). The Rules map is initialized before Position is copied. Reusing
BUILD-01's `gomo::test::makeRequest` avoids the false positive in exception cleanup.
The same compile command passed with the helper. No assertions or flags changed.

The BUILD-02 acceptance command passed both `build_release` and Release
`wkr18_fields`. All four Release C API tests passed. The full Release suite
excluding the separately run build guard had 389 passes, seven live tests skipped
and zero failures. Default smoke and `scripts/check-format.sh` passed.
