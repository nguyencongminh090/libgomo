---
id: engine-capabilities-options
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: [single-thread-event-model, profile-request-encoder, info-event-side-to-move, language-bindings]
---
# Engine identity, capabilities, typed options, fatal desync

Size L: new public core types and adapter behaviour.

## Goal
- Capabilities also say whether a search blocks the host (`blocksHost`: single-thread Rapfi WASM
  runs the whole search inside `sendCommand`) and whether a deadline can be enforced
  (`enforceableDeadline`, false when the engine cannot stop and blocks the host). Without them an
  application would trust a timer that cannot fire (owner facts 2026-12-02).
- `Limits` map to engine options through the profile: `turnTime` to `INFO timeout_turn`,
  `matchTime` to `timeout_match`, `maxDepth` to `max_depth`, `maxNodes` to `max_node`. Today that
  mapping is code in `defaultGomocupRequest`; it becomes profile data so the single-thread build,
  where the engine must enforce its own limits, is configured the same way as the multi-thread one.
- `EngineInfo` parsed from the identification reply (name, version, author).
- Declared capabilities the application can read before a search: `canStop`, rectangular boards,
  multi-PV (with a maximum), analysis command. The default Rapfi multi-thread build can stop; the
  single-thread fallback cannot hear YXSTOP (owner answer 1).
- A typed option schema (name, type, range, default, the command that sets it) read from the
  profile, instead of the free map `Rules::extensions` for engine settings (STRENGTH, STYLE,
  THREAD_NUM, SHOW_DETAIL, MAX_NODE, the PV count).
- A typed multi-PV request: how many lines to report. Parsing ranked lines exists (GOMO-07,
  GTP-07); nothing asks for N lines (today `YXNBEST N` needs `sendRaw`).
- A fatal-desync state: `ERROR Unknown command: <n>` means the command stream is out of sync.
  The adapter ends the search with an `ErrorEvent`, reports "desynced", and refuses further
  searches (`NotReady`) so the application can respawn. Today the line is a non-terminal
  `MessageEvent` (GOMO-04) and the search waits for the deadline.

Evidence from YixinBoard (`Rapfi_modif/June4/YixinBoard`): `generateAnalyzeRequest(path, multiPV)`
sends `YXNBEST N`; `EngineConfig` is a hand-written typed settings struct turned into `INFO` lines.

## Non-goals
Auto-detecting capabilities by probing the engine. Respawn (the application's, owner answer 2).
Search presets per purpose (opponent, analysis, verify, hint): application side; the library gives
the options and the application picks values.

## Constraints
- Core stays protocol-neutral; each adapter maps its protocol to the schema.
- Adding a pure virtual to `EnginePort` breaks every implementer; use a defaulted virtual or a
  separate interface.
- `stop()` returns void and is "harmless" when it cannot interrupt (README, AUD-02): an
  application must be able to learn that before it relies on it.
- Updates for new engine versions are profile data, not platform code (owner answer 9).

## Options
Capabilities:
- **A. Declared in the profile**, with adapter defaults (GTP and KataGomo: `canStop=false`).
  The integrator picks the profile for the build in use (multi vs single-thread).
- **B. Reported by the engine** (needs a reply to parse; Rapfi gives `ABOUT` only). Not enough.
- Surface: `EnginePort::capabilities()` as a defaulted virtual returning `Capabilities{}` (all
  false/unknown), plus `stop()` keeping its signature and a new `requestStop()` returning
  `Sent | Unsupported`.

Options:
- **C. `OptionSchema` in the profile; `EnginePort`-side `setOption(name, Value)`** validated
  against type and range, encoded by the profile's setter template (`INFO <key> <value>`,
  `YXNBEST <n>`). PV count is a standard option name with a capability bit.
- **D. A field `multiPv` on `Limits`.** Smallest change, but a count of lines is not a limit.
- Rules vs options: `Rules::extensions` stays for rule-like entries (Caro) until
  `profile-request-encoder` maps them; engine settings move to options.

Desync:
- **E. Profile declares fatal error patterns** (`ERROR Unknown command*`); the adapter ends the
  search, sets `Desynced` and answers `NotReady` until the transport is replaced.

## Decision
Proposed, not decided: **A + C + E**, plus the capabilities and the Limits-to-options table
above. D rejected. Needs the owner. Engine builds are separate profiles (multi: `canStop=true`,
`blocksHost=false`; single: `canStop=false`, `blocksHost=true`).

## Open questions
- Capabilities declared by the integrator through the profile only, or also by the adapter's own
  knowledge (for GTP)?
- Who owns the Rapfi V3 profile files, one per build (library repo or gomoku-vn)? gomoku-vn passes
  the text at runtime (`gomo_create`).
- Should an option sent while a search runs be queued, refused (`Busy`) or applied to the next
  search? (Rapfi V3 drops commands while thinking, AUD-08.)
- Is `Desynced` also entered for a V3 command-drop race, or only for the explicit ERROR line?
