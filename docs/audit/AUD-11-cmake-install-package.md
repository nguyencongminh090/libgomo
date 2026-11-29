---
id: AUD-11-cmake-install-package
type: audit
size: M
status: active
owner: codex
created: 2026-11-29
supersedes: []
links: [DIST-01-cmake-install-export]
---
# CMake package layout for libgomo

## Context

DIST-01 gives installed consumers the same target names used by source-tree consumers.

## Decision

Use the GNUInstallDirs header and archive destinations. Put the config and export files in
`<libdir>/cmake/libgomo`. Relative destinations let CMake resolve headers and archives from
the install prefix, including after the prefix is moved.

Build-tree aliases and installed export names derive from the same component name. The config
discovers Threads before loading the exported targets so consumers inherit their link
dependencies. Creating and exporting `gomo::process` share the same POSIX guard.

## Status

Active.
