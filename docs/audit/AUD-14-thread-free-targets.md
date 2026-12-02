---
id: AUD-14-thread-free-targets
type: audit
size: M
status: active
owner: codex
created: 2026-12-02
supersedes: []
links: [WKR-03-thread-free-targets, ADR-06-single-thread-pump-and-scheduler]
---
# Thread-free CMake targets

## Context

WKR-03 implements the target split approved in ADR-06. Native callers already link
`gomo::transport` for streams and `gomo::engine` for blocking searches and the default scheduler.

## Decision

- Export `gomo::pump` and `gomo::deadline` in both configurations. The thread-free configuration
  is selected with `GOMO_ENABLE_THREADS=OFF` and omits the native targets and their headers.
- Preserve the native target names and the adapters' transitive stream dependency in default
  builds. Define the default scheduler constructors in the native engine target.
- Select synchronization at CMake configure time and install the selected header alongside the
  libraries. In single-thread mode the locks are no-ops. A wait checks that its predicate already
  holds since a blocked host thread cannot deliver another callback.
- Verify the installed package with CMake's Threads lookup disabled. Inspect the compiled
  libgomo source and header dependencies, and drive a search through the installed targets.

## Status

Active.
