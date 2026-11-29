---
id: language-bindings
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# Bindings: C API, Python, JavaScript/WASM

Size L: new public interfaces, a new toolchain (Emscripten, Python packaging).

## Goal
Use libgomo outside C++: a stable C API, Python bindings, and a WASM build with a Web Worker
Transport for browsers (engine running on the client device).

## Non-goals
Rewriting the library in another language.

## Constraints
Depends on `single-thread-event-model` for the browser. Builds with Emscripten are unverified
(C++23, `std::expected` in Emscripten's libc++).

## Options
## Decision
## Open questions
- Which binding first?
- Spike first: build gomo_core, gomo_parse and gomo_gomocup with emcmake and measure the .wasm size?
