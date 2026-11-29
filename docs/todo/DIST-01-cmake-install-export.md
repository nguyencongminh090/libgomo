---
id: DIST-01-cmake-install-export
type: todo
size: M
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: [AUD-11-cmake-install-package]
planning: 
---
# CMake install and export so consumers can find_package(libgomo)

## Scope
Add `install()` rules for the library targets and public headers, an exported target set with the
existing `gomo::` names, and a package config file, so a consumer project can use
`find_package(libgomo)` and link `gomo::core`, `gomo::gomocup`, etc. Add a test that configures a
tiny consumer against the install tree.

## Don't
Rename targets. Install gomo-cli, tests or `third_party/`.

## Traps
`gomo::process` is POSIX only: the config must not fail on a platform where it was not built.

## Done-when
Features in `docs/features.json` with `"todo": "DIST-01"` are the owner's to add.

## Evidence

- `cmake --preset default && cmake --build --preset default -j 4` passed.
- Default CTest suite reported 316 passed and 7 optional Rapfi skips. The
  `dist01_install_consumer` test moved the staged install to a path containing a space, then
  configured, linked and ran a separate consumer against it.
- A separate smoke consumer used `find_package(libgomo CONFIG REQUIRED)` with only
  `CMAKE_PREFIX_PATH` pointing at the moved prefix. Configuration, build and execution passed.
  The install contained eight libraries, public headers and CMake package files.
- A Linux-hosted build with `CMAKE_SYSTEM_NAME=Generic` exercised installation without
  `gomo::process`. The independent consumer verified the target was absent and ran successfully.
- `scripts/check-core-deps.sh` passed. The harness check reported zero errors and one warning
  for the missing DIST-01 acceptance entries.

## Links
`CMakeLists.txt`
