---
id: engine-profile
type: planning
size: L
status: approved
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design, protocol-grammar, AUD-10-gomocup-protocol-grammar, ADR-02-extensible-engine-commands, extensible-engine-commands, engine-capabilities-options, dev-test-kit, library-use-case-layer]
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

## Phases
- **v1 (this planning)**: commands, replies (completion), messages (shapes and frames), the
  semantic vocabulary, introspection (the model itself: names, argument types, a doc string),
  and a text loader. gomo-cli moves onto it.
- **Later (needs `dev-test-kit`, a draft planning)**: the profile linter beyond load errors, and
  running a profile over a recorded transcript. Both get their own todo once `dev-test-kit` is
  approved; this planning does not wait for it.
- **Later (separate request)**: a `.ptc` importer, a TOML or JSON loader.

## Options
Rejected or deferred along the way (details under Decision): TOML or JSON as the first format
(no parser vendored, `third_party/` holds only doctest and ftxui; adding one is a toolchain
decision of its own); a command id on every `SearchEvent`; a new stateful parser object beside
the Framer; new `SearchEvent` alternatives per semantic kind; folding
`engine-capabilities-options` in; one profile per engine binary with no protocol base.

## Decision
Answers to the six questions (claude, 2026-11-29), approved by the owner on 2026-11-29 as
written. Recorded in ADR-05 (`docs/adr/ADR-05-engine-profile.md`) beside ADR-02 and ADR-04.

1. **Format: one model, first loader is the gomo-cli extension syntax moved into the library.**
   The model is plain structs: `CommandDef` (today `ExtCommandDef` without the CLI-only parts,
   plus a doc string), the grammar's `LineShape` and `FrameKind`, and a declarative event mapping
   (2 below). The loader parses text (a string, no file I/O) and returns the profile plus errors
   with `file:line`; reading files stays with the application. Definition heads the loader does
   not know (`rule`, `layout`) are handed back to the caller with their source, so gomo-cli keeps
   them and its files keep loading unchanged. The syntax grows by new heads only (`frame`,
   `doc`), never by changing existing ones. Other loaders (`.ptc` importer, TOML/JSON) produce the
   same structs and are later todos. Evidence: ADR-04 rule 1 deferred the text form to here; the
   extension syntax already has typed commands, `until=` and parse rules, and is tested.
2. **Semantic vocabulary: existing events first, then a documented `CustomEvent` convention.**
   `SearchEvent` stays the closed variant (ADR-04 rule 4). A profile shape maps a match to data,
   not code: a target and a slot-to-field table, compiled into a `ShapeMapper` by the library.
   v1 targets: `info` (depth, nodes, score, elapsed, pv, candidates: `InfoEvent`), `message`
   (`MessageEvent`), and `custom <tag>`. Standard tags with fixed field names, documented in the
   library: `gomo.cell` (coord, label, value: a cell annotation), `gomo.status` (key, value),
   `gomo.progress` (done, total, text). A product renders the standard tags; any other tag falls
   back to its raw fields in line order (what gomo-cli shows today).
3. **Reply correlation: a per-command sink, as today; no id on events.** `CommandPort::execute`
   already takes a sink per command, and GomocupEngine holds one active sink: a second command is
   Busy, and a forced one is queued and becomes active only after the old terminal event is
   delivered (`gomocup_engine.cpp` `finishLocked`, `beginCommand`). So every event of a running
   Search or Until command reaches that command's sink. A profile command that has a reply must
   declare its completion (`until=`, or a frame close); a `None` command has no reply by
   definition (its output is discarded, `beginCommand` sets `discard_`). Known limits, kept and
   documented: a late reply after a timeout, and Rapfi V3's dropped command (AUD-08), can still
   reach the next command's sink; an id would not fix either, since Gomocup lines carry no id.
4. **Framed parsing: the GRAM-05 framing layer, already decided (ADR-04).** A profile adds
   `FrameKind`s to the adapter's per-engine `Framer`; a frame maps to an event like a shape does
   (the body lines as a list field). No new parser object.
5. **Layered: protocol base plus engine overlay.** The adapter owns the protocol's built-in shapes
   (`Tier::Builtin`) and terminals (`Tier::Terminal`); a profile's shapes go into `Tier::User`
   ("user and profile shapes", ADR-04 rule 3), so a profile can redefine `MESSAGE` output but never
   claim a terminal line. A profile names the protocol it targets (`gomocup`, `gtp`, `katagomo`);
   several profile files load in order into one profile, as `--ext` files do today.
6. **`engine-capabilities-options` stays separate.** A typed option schema and capabilities are a
   second new core model with their own adapter behaviour; folded in, this planning would not
   split into todos of size M. The profile reserves room for it (a later `option` head) and that
   planning links back here.

## Todos (each at most M, build green after each; `planning: engine-profile`)
1. **EP-01** Design doc `docs/design/engine-profile.md` and the ADR: the model, where each part
   lives (I/O-free part in the library, file reading in the app), the moved code. Feature: the
   doc names the dependency that must not exist afterwards (`apps/gomo-cli` defining command or
   parse-rule syntax) and the command that proves it.
2. **EP-02** Profile model and declarative event mapping in the library (I/O-free,
   `scripts/check-core-deps.sh` passes), with the standard tags.
3. **EP-03** Text loader in the library: the extension syntax, unknown heads returned to the
   caller; gomo-cli's extension tests run against it unchanged.
4. **EP-04** Applying a profile to an adapter's parse side: shapes into `Tier::User`, frame kinds
   into the Framer (Gomocup first, then GTP/KataGomo).
5. **EP-05** Command side: building a `Command` from a `CommandDef` per protocol (today
   `GomocupProtocol::extension` in the app), introspection API.
6. **EP-06** gomo-cli migrates to the library profile; `extension_file` keeps only `rule` and
   `layout`; the feature from EP-01 passes.
7. **EP-07** `frame` and `doc` heads in the loader, standard-tag rendering in gomo-cli, docs.
   Split at todo start (2026-11-30, larger than M): EP-07 the `frame`, `map` and `doc` heads
   (owner: `map` head for the standard tags; frame body lines as one `lines` string), EP-09
   GomocupEngine frames, EP-10 gomo-cli frames, doc text, standard-tag rendering and docs.

## Open questions

## Closed
2026-12-01: every todo of this planning (EP-01..EP-07, EP-09, EP-10) is done and owner approved;
no work is left. The status stays `approved` because the harness gate (`GATE-L-NO-PLANNING`)
needs it for the done todos that name this planning.
