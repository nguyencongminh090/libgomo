---
id: dev-test-kit
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# Public test and observability kit for engine integrators

Size L: adds public library headers and targets (an interface), and moves code that today lives
in `tests/` and `apps/gomo-cli` into the library.

## Goal
A developer who wires their own engine can test and debug it without writing harness code:
- a scriptable fake engine (today `tests/fake_engine/fake_gomocup.cpp`, `tests/support/command_fakes.hpp`);
- a record/replay Transport: record a real session to a transcript, replay it as a test without the engine;
- a logging/trace Transport decorator with direction (`>`/`<`) and timestamps (today
  `RawLogTransport` in `apps/gomo-cli`);
- a classified transcript: each entry holds direction, time, raw line, the event the parser made
  of it, and the id of the running command. YixinBoard's `EngineLogModel`
  (`src/ui/engine_log_model.h`) only tags lines by prefix; its bounded buffer and clipboard rules
  stay in the product;
- a protocol conformance runner: standard scenarios (start, stop mid-search, command while Busy,
  engine exits, ERROR line) against a real engine binary, reporting which step broke the protocol.

## Non-goals
Protocol-specific features (torus, portals, styles). A GUI.

## Constraints
Kit targets must not leak into `gomo_core` (`scripts/check-core-deps.sh`). gomo-cli keeps working
after `RawLogTransport` moves.

## Options
## Decision
## Open questions
- One `gomo::testkit` target, or separate `gomo::trace` (shipped) and `gomo::testkit` (test-only)?
- Transcript format: plain text with direction markers, or JSON lines?
- Conformance runner: a library API, a CLI tool, or both?
