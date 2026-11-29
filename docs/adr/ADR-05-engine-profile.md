---
id: ADR-05-engine-profile
type: adr
size: L
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: [engine-profile, EP-08-engine-profile-design, ADR-02-extensible-engine-commands, ADR-04-protocol-grammar-layer, AUD-10-gomocup-protocol-grammar, engine-capabilities-options, dev-test-kit]
---
# An engine is described once, in a profile the library owns
A hard-to-reverse architecture decision. Immutable; supersede it with a new one.

## Context
A developer with their own engine (custom commands, custom output) must today write C++ or use
gomo-cli's `--ext` file, whose loader, command building and regex rules live in the app
(`apps/gomo-cli/core/extension_file.*`, `wiring/gomocup_protocol.cpp`). Every other product would
rewrite them. YixinBoard's `.ptc` showed the failure modes to avoid: extensions run only after
built-in rules, a reply is not tied to its command, parsing is per line, output reaches only fixed
UI sinks. ADR-02 opened the seams (`Command`, `CustomEvent`, `chainParsers`); ADR-04 made the
parse layer data (tokens, `LineShape`, `ShapeSet` tiers, `Framer`). Planning
`features/engine-profile/planning.md` was approved by the owner on 2026-11-29.

## Decision
A profile is a library model: commands, reply completion, line shapes and frames, built from the
ADR-04 structs. Six rules, as approved in the planning:

1. **One model, first loader is the extension syntax.** The model is plain structs in a new
   protocol-neutral, I/O-free library module `gomo::profile`. The first loader parses the gomo-cli
   extension syntax from a string; reading files stays with the application. Heads the loader does
   not know (`rule`, `layout`) go back to the caller with their source. The syntax grows by new
   heads only. Other loaders (`.ptc`, TOML, JSON) are later work that produces the same structs.
2. **Semantic vocabulary on existing events.** `SearchEvent` stays closed. A profile shape maps a
   match by data (a target and a slot-to-field table) to `InfoEvent`, `MessageEvent` or
   `CustomEvent`. Standard tags `gomo.cell`, `gomo.status`, `gomo.progress` have documented
   fields; a product shows any other tag as its raw fields in line order.
3. **Correlation by a per-command sink, no event id.** `CommandPort::execute` takes a sink per
   command and an adapter has one active sink at a time. A profile command with a reply declares
   its completion; a `None` command has no reply. A late reply after a timeout, and Rapfi V3's
   dropped command (AUD-08), may reach the next sink; Gomocup lines carry no id, so an id field
   could not fix it. Documented, not guarded.
4. **Multi-line output uses the ADR-04 `Framer`.** A profile adds frame kinds to the adapter's
   per-engine Framer; no other stateful parser.
5. **Layered: protocol base plus engine overlay.** Adapter shapes stay in `Tier::Terminal` and
   `Tier::Builtin`; profile shapes go into `Tier::User`, so a profile can redefine `MESSAGE` output
   but never claim a line that ends a search. A profile names its protocol; several files load in
   order into one profile.
6. **Capabilities and typed options stay in `engine-capabilities-options`**, a separate planning;
   the profile syntax keeps room for a later `option` head.

## Consequences
- New library target and headers (`include/gomo/profile/`, `src/profile/`), linked to
  `gomo::core` and `gomo::parse` only; no I/O, thread or process header and no protocol name in
  its includes. `std::regex` (parse rules) lives there, not in `gomo_core`.
- Protocol-specific parts go to the protocol modules: building a `Command` from a profile command
  and the terminal-line check for Gomocup in `gomo_gomocup`; GTP and KataGomo answer Unsupported
  until a todo adds them.
- gomo-cli loses its command and parse-rule syntax (`ExtCommandDef`, `ExtParseRule`, the regex
  wiring) and keeps `rule`/`layout` keys, CLI coordinate notation and its built-in-name check.
  Its `--ext` files load unchanged; the existing extension tests are the safety net.
- Introspection is the model: products list commands, argument types and doc strings from it.
- The linter and transcript replay wait for `dev-test-kit`.
- Work is split into EP-01..EP-07, each M, build green after each; EP-08 is the design doc.
