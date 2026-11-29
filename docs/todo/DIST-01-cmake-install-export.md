---
id: DIST-01-cmake-install-export
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: []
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

## Links
`CMakeLists.txt`
