---
id: EP-08-engine-profile-design
type: design
size: M
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: [engine-profile, ADR-05-engine-profile, ADR-04-protocol-grammar-layer, ADR-02-extensible-engine-commands, CLI-11-gomo-cli-design, EP-01-profile-design-adr]
---
# Engine profile design
Settled design of the engine profile: the model, where each part lives, and which gomo-cli code
moves into the library. Decisions and their reasons are in ADR-05 and planning `engine-profile`.

## Intent
An engine is described once, as data, and any product on libgomo can send its commands and read
its output with no engine-specific code. The first source of that data is the gomo-cli `--ext`
syntax, so existing files keep working. The move must leave the library protocol-neutral where
it was (core, profile) and keep file I/O in the application.

## Structure
```
gomo_core      tokens, LineShape, ShapeSet, Command, Value, SearchEvent      (unchanged)
gomo_parse     Framer, LineParser, parserShape                                (unchanged)
gomo_profile   NEW  model + loader + mapping + completion; links core, parse only
gomo_gomocup   + command building from a profile command, terminal-line check
gomo_gtp, gomo_katagomo   + Unsupported for profile commands (until a todo adds them)
apps/gomo-cli  keeps rule/layout keys, CLI cell notation, built-in names, file reading, UI
```

What moves, from where to where (EP-02..EP-06):

| Today (gomo-cli) | After | Todo |
|---|---|---|
| `ExtType`, `ExtSource`, `ExtUntil`, `ExtField`, `ExtCommandDef` (no CLI name check) | `gomo::profile` `ArgType`, `Source`, `Until`, `Field`, `CommandDef` (+ `doc`) | EP-02 |
| nothing (regex rules emit only `CustomEvent`) | `profile::EventMap`: target `info`/`message`/`custom <tag>` + slot-to-field table; standard tags `gomo.cell`, `gomo.status`, `gomo.progress` | EP-02 |
| `parseExtensionFile`, `fieldValue`, the quoting `tokenize` (`core/tokenizer`) | `profile::load(file, text, Profile&)` returns errors and the unknown-head lines; one tokenizer, gomo-cli's command line uses the library's | EP-03 |
| `extensionLineParser` (regex rules into `Tier::User`) | `profile::userShapes(profile)` for `Tier::User`; the adapter's `extraParser` seam stays | EP-04 |
| `checkGomocupParseRules`, `kTerminalSamples`, tier-1 guard | `gomo_gomocup`: `dropGomocupTerminalShapes`, `gomocupTerminalSamples`, `gomocupProfileParser` (guard + user shapes) | EP-04 |
| `GomocupProtocol::extension` (`setup=`, `block=`, terminator) | `gomo_gomocup` `encode::profileCommand(def, args, request)` | EP-05 |
| `until=` predicate in `Session::extension`, `matchesToken` | `profile::completion(until, isErrorReply)` returns `Command::Until`; error classification stays a caller callback (`library-use-case-layer`) | EP-05 |
| `Extensions`, `commandArgs` (letter cells), built-in name check, `ExtEntry` | stay in gomo-cli; `Extensions` holds a `profile::Profile` plus its entries | EP-06 |

`frame`, `map` and `doc` heads come in EP-07; GomocupEngine frames in EP-09; gomo-cli frames, doc
text and rendering of the standard tags in EP-10 (EP-07 split at its start, 2026-11-30).

## Interfaces
Names are a sketch; each todo fixes them with doc comments in `include/gomo/profile/`.

- `profile::Profile { std::string protocol; std::vector<CommandDef> commands;
  std::vector<ShapeDef> shapes; std::vector<FrameDef> frames; }`. Plain data, copyable;
  introspection is reading it (`find(name)`, `commandNames()`).
- `CommandDef { name, head, args (ArgType...), setupPosition, blockPosition, terminator,
  until (optional Until), force, doc, source }`. `name` is the command's word; whether it
  clashes with a product's own command words is the product's check.
- `ShapeDef { tag, pattern | LineShape-style pattern, fields, EventMap map, source }`. A regex
  rule keeps today's meaning (`custom <tag>`, fields by capture group).
- `FrameDef { name, open, close, body (optional), map, source }` (EP-07): regex patterns as
  text; a complete frame maps from three String fields `open`, `lines` (body joined by `\n`),
  `close` (`frameFields()`). `checkFrameDef`. In `profile/frames.hpp`:
  `userFrames(const Profile&) -> std::expected<std::vector<parse::FrameKind>, std::string>`
  (kinds in profile order, named after the frames) and `frameEvent(const FrameDef&,
  const parse::Frame&) -> SearchEvent`. The loader's `map <rule-or-frame> <target> [to=from...]`
  head reaches the Info/Message targets and the standard tags (owner, 2026-11-30); `doc
  <command> <text>` sets `CommandDef::doc`.
- `gomo_gomocup` (EP-09): `GomocupFrames { parse::Framer framer; std::function<SearchEvent(const
  parse::Frame&)> toEvent; }` as GomocupEngine's fourth constructor argument (fed before the
  parser; the engine adds the Gomocup terminals; an aborted frame's lines are parsed one by one
  before the terminal event or the close's ErrorEvent), built by `gomocupProfileFrames(profile,
  protect)`.
- `LoadResult { std::vector<LoadError> errors; std::vector<UnknownLine> unknown; }` from
  `load(std::string_view file, std::string_view text, Profile& into)`. Never throws; a bad line is
  skipped and reported, the rest loads (today's behaviour).
- `std::expected<std::vector<grammar::LineShape>, std::string> userShapes(const Profile&)`:
  compiled once, immutable after, shared by reader threads (as gomo-cli's
  `extensionLineParser` did before EP-06); a bad shape is an error, never an exception.
- `Command::Until completion(const Until&, std::function<bool(const SearchEvent&)> isErrorReply)`
  and `bool matchesToken(const SearchEvent&, std::string_view)` in `profile/completion.hpp`
  (EP-05): a terminal event always ends it; an empty callback means no error reply; a token also
  matches a CustomEvent whose tag equals it (gomo-cli's `--until about`).
- `gomo_gomocup`: `encode::profileCommand(const profile::CommandDef&, std::span<const Value>,
  const SearchRequest&) -> std::expected<Command, EngineError>` (completion None, the caller sets
  `completion`; bad arguments or a def failing `checkCommandDef` are Unsupported), built on
  `encode::gomocupSetupLines(request)` and `encode::gomocupWallLines(layout)` in
  `gomocup_encode.hpp` (EP-05: the layout-aware setup moved from gomo-cli; since EP-06 gomo-cli calls it
  and its old copy is frozen in `tests/cli/legacy`);
  `dropGomocupTerminalShapes(profile::Profile&) -> std::vector<profile::LoadError>` (removes and
  reports shapes matching a terminal sample) and `gomocupProfileParser(const profile::Profile&,
  parse::LineParser protect = {}) -> std::expected<parse::LineParser, std::string>` (user shapes
  behind a `Tier::Terminal` guard; `protect` lets an app guard its ABOUT reply too).

### Boundary check (the dependency that must not exist afterwards)
After EP-06: `apps/gomo-cli` defines no command or parse-rule syntax and no regex rule wiring, and
`gomo_profile` stays I/O-free and protocol-neutral. Feature `EP-06-boundary` runs:
```
! grep -rnE 'parseCommandLine|parseRuleLine|ExtParseRule|ExtCommandDef|ExtField|ExtUntil|std::regex' apps/gomo-cli \
&& test -d include/gomo/profile && test -d src/profile \
&& ! grep -rnE '#include[[:space:]]*<(iostream|istream|ostream|fstream|sstream|cstdio|thread|mutex|atomic|condition_variable|future|filesystem)>' include/gomo/profile src/profile \
&& ! grep -rnEi '#include[[:space:]]*["<][^">]*(gomocup|gtp|katagomo|rapfi|transport|process)' include/gomo/profile src/profile \
&& scripts/check-core-deps.sh
```

## Trade-offs
- **Regex in the library.** Kept for compatibility with existing `parse` lines; it lives in
  `gomo_profile`, not `gomo_core`, so a consumer of the core alone does not pull `<regex>`. Typed
  shape patterns in the syntax can come later without breaking regex rules.
- **Error-reply classification stays outside.** `until=error` needs "is this an engine error
  reply", which is protocol knowledge now in gomo-cli's `ProtocolCommands`. The profile takes it
  as a callback instead of moving `ProtocolCommands` early (that is `library-use-case-layer`).
- **CLI cell notation stays in the app.** The library types arguments as `Value` (`x,y` cells);
  `h8` letters are a CLI notation, so `commandArgs` stays in gomo-cli.
- **One tokenizer moves.** The loader needs gomo-cli's quoting tokenizer; moving it beats a second
  copy, at the cost of gomo-cli's command parser depending on `gomo::profile`.
- **Correlation limits.** A late reply after a timeout, or a command Rapfi V3 dropped (AUD-08),
  can reach the next command's sink (ADR-05 rule 3). Documented in the profile header, not guarded.
- **Legacy copy for the old extension tests** (owner, 2026-11-30): after EP-06 the extension
  tests that name gomo-cli's old types build against a frozen copy in `tests/` and act as the
  oracle for new tests on `profile::load`; they no longer exercise gomo-cli's own code.
- **Gomocup only at first.** `setup=position` and `block=position` are Gomocup notions; GTP and
  KataGomo return Unsupported for profile commands, as gomo-cli does today.
