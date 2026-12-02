---
id: AUD-16-profile-option-bindings
type: audit
size: M
status: active
owner: codex
created: 2026-12-02
supersedes: []
links: [WKR-09-option-schema, ADR-08-engine-capabilities-and-options]
---
# Profile option syntax and limit bindings

## Context

ADR-08 approves typed settings, immediate writes while idle and a profile-driven limit table.
WKR-09 defines the concrete syntax and behavior for the Gomocup adapter.

## Decision

- Use `option` for scalar types, inclusive numeric `min` and `max`, an optional `default`
  for discovery, and exactly one `{value}` in a single-line `setter`. The loader rejects
  malformed definitions and settings use the exact `Value` alternative. Writing an option
  reports transport success. Defaults are metadata for applications to inspect.
- Use `limit <field> option=<name>` to bind a limit to an earlier integer option. Omitted request
  fields emit no line. An empty binding table uses the traditional Gomocup keys. With bindings,
  an unmapped or out-of-range requested limit returns `Unsupported` before writing any lines.
  Lines are ordered by `Limits`, independently of the declaration order in the profile.
- Use `pvCount` for a positive integer setting, capped by a positive `maxMultiPv`. Rapfi V3's
  `nbest()` starts `think()` on the current board immediately and `BEGIN` resets the PV count to
  one. The V3 example therefore exposes its `INFO` settings. A V3 multi-PV search needs the
  search command path to set up the board and receive its result.

## Status

Active.
