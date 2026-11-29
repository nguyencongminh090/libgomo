---
id: engine-capabilities-options
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# Engine identity, capabilities and typed options

Size L: new public core types and adapter behaviour.

## Goal
- `EngineInfo` parsed from the identification reply (name, version, author).
- Declared capabilities: can stop mid-search, rectangular boards, multi-PV, analysis command.
  (Example: a single-thread Rapfi WASM build cannot hear YXSTOP.)
- A typed option schema (name, type, range, default), like UCI `option`, instead of the free map
  `Rules::extensions` for engine settings.

- A typed multi-PV request: how many lines the engine should report. Parsing ranked lines exists
  (GOMO-07, GTP-07), but `Limits`/`SearchRequest` have no field to ask for N lines; today a caller
  needs `sendRaw`, a custom `RequestEncoder` or an extension command.

Evidence from YixinBoard (the owner's earlier GUI, `Rapfi_modif/June4/YixinBoard`):
- `GomocupProtocol::generateAnalyzeRequest(path, multiPV)` sends `YXNBEST N` after the board.
- `EngineConfig` is a typed settings struct (timeout_turn/match, time_increment, max_depth,
  max_node, thread_num, hash_size, SHOW_DETAIL) plus free `customParams`, turned into `INFO`
  lines by `generateConfig`. That is the option schema this planning asks for, written by hand.

## Non-goals
Auto-detecting capabilities by probing the engine.

## Constraints
Core stays protocol-neutral; each adapter maps its protocol to the schema.

## Options
## Decision
## Open questions
- Capabilities declared by the integrator, reported by the engine, or both?
- Are options separate from Rules, or does Rules keep extensions for rule-like settings only?
- Multi-PV count: a field on `Limits`, on `SearchRequest`, or an engine option? Each protocol
  maps it differently (Gomocup/Rapfi `YXNBEST N`, KataGomo analyze settings), and an engine
  without multi-PV must refuse it (Unsupported) or ignore it: which one?
