---
id: GRAM-05-framing-layer
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar]
planning: protocol-grammar
---
# Framing layer for multi-line engine output

## Scope
A stateful framing layer in front of the semantic mapping (ADR-04 rule 5): a frame kind is an open
shape, body shapes and a close shape; per-engine state, on the reader thread, never blocking. Prove
generality with two frame kinds in tests: Rapfi `INFO PV i` ... `INFO PV DONE` and the GTP reply
envelope (`=`/`?` header with optional id, body, blank line).

## Don't
Move `GtpEngine` onto it (GRAM-07); change reply-to-command correlation or Busy.

## Traps
A frame left open when the engine dies or a terminal line arrives must not swallow the terminal
line: a terminal shape always closes or aborts the open frame first.

## Done-when
Features in `docs/features.json` (owner-approved 2026-11-29), all `"passes": false` until checked:
- `GRAM-05-tests`: WHEN the gram05_ tests run THEN both frame kinds assemble from line sequences, an interrupted frame never hides a terminal line
  (checked_by: `ctest --preset default -R '^gram05_' --no-tests=error --output-on-failure`).
- `GRAM-05-suite`: WHEN the whole suite, the core dependency check and the format check run THEN
  everything passes, with no existing test edited.

## Evidence
2026-11-29 (orchestrator wave 4; brief by opus designer, code by Claude sonnet high):
- New `include/gomo/parse/frame.hpp` (`gomo::parse`, per ADR-04): `FrameLine` tests
  (`codeLine`, `shapeLine` over `matchShape`), `FrameKind{name, open, body, close}`, owning
  `Frame`, and `Framer` (`add`, `addTerminal`, `feed` -> `FrameStep{role, ended}`, `reset`).
  Order while open: terminal (aborts, line is Outside), close, body, else Outside; frames do
  not nest. One `Framer` per engine on the reader thread; not thread-safe, never blocks.
- `gtp_parser.hpp`: `gtpReplyFrame()` (open = `parseGtpResponseHeader`, body = non-empty line,
  close = empty line) and `readGtpReply(Frame)` -> `GtpReply{ok, id, text}`, joined as
  `GtpEngine` does today. The Rapfi `INFO PV` kind exists only as a test fixture (wire format
  not verified against a source).
- Open for GRAM-06/07: no "a new open closes the previous frame" rule; GTP analysis `info`
  lines are body lines, so GRAM-07 must keep them out of the reply text.
- Verification:
  - `ctest --preset default -R '^gram05_' --no-tests=error --output-on-failure`: 8/8 passed.
  - GRAM-05-suite (build, `ctest --preset default`, check-core-deps, check-format): 292/292
    passed, all scripts passed; `node scripts/harness/harness-check.mjs`: 0 findings.
## Links
YixinBoard `src/engine/gomocup_protocol.h` (INFO PV state machine), `include/gomo/parse/gtp_parser.hpp`
