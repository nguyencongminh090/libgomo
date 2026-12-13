---
id: AUD-27-classic-worker-transport
type: audit
size: M
status: active
owner: codex
created: 2026-12-14
supersedes: []
links: [WKR-20-classic-worker-transport]
---
# Classic Worker transport

## Context
Classic Workers use `importScripts` and cannot parse ES module exports.

## Decision
Generate the script in the wasm build directory from the two named declarations in
the ES module. A strict function scope preserves module strictness and prevents
private helpers from colliding with engine globals. Publish both bindings on
`globalThis`. The classic replay builds the file afresh and evaluates it as a script
in a separate Node VM context so unsupported module syntax fails the check.

## Status
active
