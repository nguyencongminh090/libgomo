---
id: engine-profile
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: [protocol-grammar, AUD-10-gomocup-protocol-grammar, ADR-02-extensible-engine-commands, extensible-engine-commands, engine-capabilities-options, dev-test-kit, library-use-case-layer]
---
# Engine profile: a declarative description of an engine, owned by the library

Size L: new public core model and loader, moves the gomo-cli extension file into the library,
changes how parsing and commands relate; needs an ADR beside ADR-02.

## Goal
libgomo is the bridge between an engine and a product. A developer with their own engine (custom
commands, custom output) describes it once, in a profile, and every product built on libgomo
understands it without engine-specific code. The profile holds:
- **Commands**: name, typed arguments, the lines they send, when they finish (today
  `Command` None/Search/Until, ADR-02).
- **Replies per command**: shape (one line, a block closed by a terminator, a stream until a
  condition) and result type; every event a reply produces carries the id of its command.
- **Messages**: framed, stateful parsing of multi-line output (open line, body lines, close line),
  not only one line at a time (`LineParser` is a function of one line today).
- **A semantic vocabulary**: standard kinds a product can render without knowing the engine
  (for example cell annotation, status field, progress, PV/eval), so user-defined output is not
  only a free `CustomEvent{tag, fields}`.
- **Options and capabilities** (see Open questions on `engine-capabilities-options`).
- **Introspection**: list commands, argument types, docs, so a product can generate a palette,
  completion or a form.
- **Tooling**: a profile linter, and running a profile over a recorded transcript to report what
  each line became and which lines stay `UnparsedEvent` (uses `dev-test-kit`).

## Evidence
- AUD-10 (`docs/audit/AUD-10-gomocup-protocol-grammar.md`): Gomocup as a small typed language
  (token types, four command shapes, reply shapes, semantics) and which layers libgomo models.
- YixinBoard (`Rapfi_modif/June4/YixinBoard`, the owner's earlier GUI), `.ptc` extension
  (`src/engine/protocol_extension.h`, `GomocupProtocol::parseLine`), is the project's bottleneck:
  1. Extensions only run last: `tryExtensionReply` sees a line only when no built-in rule claimed
     it, so a user cannot extend or redefine `MESSAGE`/`INFO` output.
  2. `on_reply` patterns match any line; a reply is not tied to the command that caused it.
  3. Parsing is per line and stateless: no multi-line blocks.
  4. Output goes to three fixed UI sinks (`set_status_field`, `toast`, `log`), never into the
     product's model (cells, PV, eval).
- libgomo already fixes part of it (ADR-02): `chainParsers` runs the custom parser first,
  `Command` knows when it is finished, `Value` is typed, `CustomEvent` carries typed fields.
- The gomo-cli extension file (`apps/gomo-cli/core/extension_file.hpp`: typed commands, regex
  parse rules to CustomEvent, `until=`) is the closest thing to a profile, but lives in an app,
  so each product would rewrite the loader.

## Non-goals
Engine-specific features (torus, portals, Rapfi styles) beyond what a profile can express.
A scripting language inside the profile (the `.ptc` action DSL is a warning, not a target).

## Constraints
- The profile model and its parsing stay in the protocol-neutral, I/O-free core where possible
  (`scripts/check-core-deps.sh`); file loading lives outside the core.
- Opt-in: an application with no profile keeps today's behaviour (ADR-02 rule).
- A custom parser still must not turn a line that ends a search into a non-terminal event.
- gomo-cli migrates to the library profile; its extension file format keeps loading.

## Options
## Decision
## Open questions
- File format: keep the gomo-cli extension syntax, TOML (like `.ptc`), or JSON with a schema?
  One model with several loaders (including a `.ptc` importer)?
- Does `engine-capabilities-options` become part of this planning (superseded), or stay separate?
- Reply correlation: a command id on every event (changes `SearchEvent`/`EventSink`), or a
  per-command sink?
- Framed parsing: a stateful parser object per engine, or a framing layer in front of
  `LineParser`?
- The semantic vocabulary: which standard kinds are in the first version, and how does a product
  render an unknown kind (fallback to the raw fields)?
- Is the profile per engine binary, per protocol, or layered (protocol base plus engine overlay)?
