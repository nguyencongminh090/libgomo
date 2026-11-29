---
id: GRAM-10-cli-info-lines-format-setter
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-04-protocol-grammar-layer, GRAM-09-command-shapes-encoding]
planning: protocol-grammar
---
# gomo-cli INFO setting lines through formatSetter

## Scope
gomo-cli's `gomocupSetupLines` and `GomocupProtocol::extension`
(`apps/gomo-cli/wiring/gomocup_protocol.cpp`) still build `INFO <key> <value>` lines with
`std::to_string`. Build them with GRAM-09's `Setter` / `formatSetter` so the app and the library
encoders format values the same way (GRAM-09 Trap: encode and parse agree by construction).

## Don't
Change the bytes sent to the engine for any existing setting; change the extension file format or
the library encoders.

## Traps
GRAM-09 was briefed with `apps/` out of scope, so this was left over (reviewer finding 5,
2026-11-29). Freeze today's output in a test first (as the GRAM-06..09 oracles did) and compare.

## Done-when
Acceptance lives in `docs/features.json` (owner adds features before this todo starts): the
gomo-cli setup and extension lines are byte-identical to today's, and no `INFO` line in
`apps/gomo-cli` is assembled by hand.

## Evidence

## Links
`apps/gomo-cli/wiring/gomocup_protocol.cpp`, `include/gomo/core/command_port.hpp` (`Setter`),
`docs/todo/GRAM-09-command-shapes-encoding.md` Evidence.
