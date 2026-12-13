---
id: BUILD-02-release-search-request
type: todo
size: M
status: backlog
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
Owner acceptance pending. Verify with `ctest --preset default -R build_release`.

## Evidence
During WKR-21, GCC 15 reported `-Werror=maybe-uninitialized` compiling the
C API test at -O3. The test source, headers and build definitions match 5961564.
