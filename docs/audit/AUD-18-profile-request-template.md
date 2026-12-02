---
id: AUD-18-profile-request-template
type: audit
size: M
status: active
owner: claude
created: 2026-12-03
supersedes: []
links: [WKR-11-profile-request-template, ADR-09-profile-request-encoding]
---
# Profile request template syntax and rootExclusions wiring

## Context

ADR-09 approves describing the search request script in the engine profile (ordered conditional
steps, rule table, limits, layout, board block with `x,y,3` walls and `rootExclusions` with
`YXBLOCKRESET` / `YXBLOCK .. DONE`) while keeping `RequestEncoder` as the C++ escape hatch.
WKR-11 defines the concrete profile syntax, `SearchRequest::rootExclusions` field, and Gomocup
adapter / Rapfi V3 profile wiring.

## Decision

- Add `std::vector<Coord> rootExclusions{}` to `SearchRequest` and `kRootExclusionsOption`
  (`"rootExclusions"`) to `gomo/core/option_schema.hpp`. `defaultGomocupRequest` and
  `gomocupRequestWithOptions` refuse non-empty `rootExclusions` with `EngineError::Unsupported`.
- Add `gomo/profile/request.hpp` (`RuleMapping`, `RequestCondition`, `RequestLoop`, `LineStep`,
  `ForEachStep`, `LimitsStep`, `BlockStep`, `RequestTemplate`, `checkRequestTemplate`,
  `encodeRequest`, `requestEncoder`) and `Profile::request`. Keep `gomo_profile` protocol-neutral
  and I/O-free.
- Add two loader heads without taking `rule` or `layout` (still returned as `UnknownLine` for
  gomo-cli):
  - `rule-map board=<freestyle|standard|renju> [opening=<free|swap1|swap2>] [ext=<k>=<v>,...]
    value=<text>` matches `(board, opening, extensions)` exactly so unknown or extra extensions
    return `EngineError::Unsupported`.
  - `request [when=<cond>] line="..." | each=<wall|portal|root_exclusion> line="..." |
    limits=options | block="<head>" (move="..." [wall="..."] | each=<loop> entry="...")
    terminator="<end>"` appends ordered steps, validating placeholders, conditions and templates at
    load time.
- At encode time, `encodeRequest` refuses with `EngineError::Unsupported` (before writing any line)
  whenever a requested feature cannot be expressed: invalid rules, unmapped rules, unknown layout
  extensions, off-board `rootExclusions`, unmapped/out-of-range limits, or a requested rectangular
  board, `maxMoves`, torus, walls, portals or `rootExclusions` not handled by any executed step.
- Place `YXBLOCKRESET` and conditional `YXBLOCK .. DONE` after `START`/`RECTSTART` in
  `apps/gomo-cli/examples/rapfi-v3.ext` because Rapfi V3 guards both `YXBLOCKRESET` and `YXBLOCK`
  with `CheckBoardOK` (`Rapfi/command/gomocup.cpp:1168-1170`), while `YXBLOCK` survives `START`
  (AUD-08). Empty walled boards emit `BOARD` with `x,y,3` lines instead of `BEGIN` so every board
  block carries its walls.
- Add `gomocupProfileRequestEncoder` and `gomocupProfileBlocks` in `gomo/gomocup/gomocup_profile.hpp`,
  accept `GomocupEngine::setOption("rootExclusions", std::vector<Coord>)` when an encoder is
  installed (stored for subsequent searches, full replace, validated on board at `startSearch`),
  and wire the profile request encoder and block rules into `gomo-cli`.

## Status

active

## Supersedes

none
