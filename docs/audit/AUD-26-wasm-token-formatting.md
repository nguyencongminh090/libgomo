---
id: AUD-26-wasm-token-formatting
type: audit
size: M
status: active
owner: codex
created: 2026-12-14
supersedes: []
links: [WKR-21-wasm-size, 2026-12-14-wasm-size]
---
# Core token formatting for the Worker bundle

## Context
The Worker needs fixed token spellings. Linking the general format parser
for those tokens pushed the bundle past its raw size budget.

## Decision
Use the existing integer and coordinate formatters for compound tokens.
Use the default floating-point overload of `std::to_chars` for the same
shortest representation as `std::format("{}")`. Keep one implementation for
native and wasm builds and compare edge cases against the old formatter in
native tests. The measured savings let us retain profile regex support,
RTTI, the full C API and the existing build flags.

## Status
active
