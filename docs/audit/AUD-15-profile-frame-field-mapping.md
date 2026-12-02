---
id: AUD-15-profile-frame-field-mapping
type: audit
size: M
status: active
owner: codex
created: 2026-12-02
supersedes: []
links: [WKR-07-frame-typed-fields, ADR-11-frame-typed-fields, ADR-01-info-event-candidates]
---
# Typed profile frame mapping

## Context

WKR-07 implements the typed captures approved in ADR-11. ADR-01 defines the top-level score
and principal variation as the best-line summary.

## Decision

- Put `field` lines directly after their frame and before its `map`. Each rule has one ECMAScript
  capture group. Take the first value that converts successfully in open, body, close order.
  Omit missing and invalid captures. Reserve `open`, `lines` and `close` for frame text.
- Share scalar field types with `parse`. Store scores as `Score` values and support coordinate
  lists (`coords`) for frame captures. Preserve the existing command argument types.
- Compile regexes when setting up the adapter. An `info` map can use `pvCount` for a positive
  count and `candidate.index` for a zero-based index converted to a one-based rank.
  A lower-ranked frame keeps its score and variation in its candidate, per ADR-01.
- Use `winrate scale=<number>` for the raw value of a certain win. Dividing by the scale produces
  a rate in [0, 1]. The Rapfi V3 example uses scale 1 and declares its perspective unknown,
  as the fixtures do not independently establish whose viewpoint the engine uses.

## Status

Active.
