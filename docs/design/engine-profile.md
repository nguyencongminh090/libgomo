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
An engine profile describes extra commands and output formats as data. The library loads that
data from text and compiles it for the protocol adapter. The application supplies the text and
decides how to present the resulting events.
[Engine profile ADR](../adr/ADR-05-engine-profile.md) ·
[Planning](../../features/engine-profile/planning.md)

## Intent
Applications can share an engine's command and output definitions. The profile format extends
gomo-cli's existing `--ext` syntax. Protocol-neutral definitions live in the library, file I/O
lives in the application, and wire-level behaviour lives in the adapter.

## Structure
| Layer | Responsibility |
|---|---|
| `gomo::core` | Typed tokens, `LineShape`, `ShapeSet`, `Command`, `Value` and `SearchEvent` |
| `gomo::parse` | `Framer`, `LineParser` and `parserShape` |
| `gomo::profile` | Profile model, text loader, event mapping, shape and frame compilation, command completion. Links `gomo::core` and `gomo::parse`. |
| `gomo::gomocup` | Builds wire commands and installs profile shapes and frames with protocol guards |
| gomo-cli | Reads files, handles rule and layout keys and CLI cell notation, checks built-in command names, and renders events |

The profile line parser can be used through adapter parser hooks. Gomocup provides profile
command encoding and profile frame assembly. The CLI reports unsupported profile commands
and ignored profile frames when configured for GTP or KataGomo.
[CLI design](gomo-cli.md)

## Interfaces
The [profile headers](../../include/gomo/profile/) define the model and its public API.

- `profile::Profile { std::string protocol; std::vector<CommandDef> commands;
  std::vector<ShapeDef> shapes; std::vector<FrameDef> frames; }`. Plain data, copyable;
  lookups use `find(name)`, `commandNames()`, `findShape(name)` and `findFrame(name)`.
- `CommandDef { name, head, args (ArgType...), setupPosition, blockPosition, terminator,
  until (optional Until), force, doc, source }`. `name` is the command's word; whether it
  clashes with a product's own command words is the product's check.
- `ShapeDef { name, pattern, fields, EventMap map, source }` holds an ECMAScript regex and
  one typed field per capture group. By default a match emits a `CustomEvent` tagged with the
  rule name.
- `FrameDef { name, open, close, body, map, source, fields }` uses regexes to identify frame lines.
  Without a `body` pattern, every line inside the frame qualifies as body text. With a
  `body` pattern, unmatched lines go to the line parser while the frame stays open.
  `userFrames` compiles the frame kinds in profile order. `compileFrameMapper` compiles
  each field's capture regex and maps the first valid typed capture along with `open`,
  `lines` (body joined by `\n`), and `close`. Use `frameEvent` for a one-off conversion.
  [Frame API](../../include/gomo/profile/frames.hpp)
- `map <rule-or-frame> <target> [to=from...]` selects Info, Message or a custom tag. The
  standard custom tags describe a cell note, a status field or task progress
  (`gomo.cell`, `gomo.status`, `gomo.progress`). The field schema applies to both
  shapes and frames. `doc <command> <text>` sets `CommandDef::doc`.
  `winrate scale=<number>` tells the mapper which raw win-rate value represents 1.0.
  [Profile file syntax](../../include/gomo/profile/loader.hpp)
- `option <name> type=<int|double|bool|string> [min=<value>] [max=<value>]
  [default=<value>] setter="command {value}"` declares a typed setting in `Profile::options`.
  Bounds are inclusive. Default values describe the engine's settings for callers to inspect.
  `GomocupEngine` accepts the table at construction and writes one validated setter line through
  `EnginePort::setOption` while idle. For `pvCount`, the value is a positive integer and any
  positive `Capabilities::maxMultiPv` also caps it.
- `limit <turnTime|matchTime|maxDepth|maxNodes> option=<name>` maps a search limit to a declared
  integer option. Times use milliseconds. The built-in Gomocup request encoder uses the
  traditional `INFO` settings when the table is empty. With bindings, a supplied limit needs
  a binding and a value accepted by the target option. Custom request encoders can use
  `encode::gomocupLimitLines` to apply the table.
- `fatal regex="<ECMAScript>"` declares a fatal engine `ERROR` pattern in `Profile::fatalErrors`.
  `profile::fatalErrorMatcher` and `gomocupProfileFatalErrors` compile them into a thread-safe
  `FatalErrorMatcher` passed to `GomocupEngine`. An explicit `ERROR` line matching any pattern
  ends the running work with an `ErrorEvent`, moves the adapter to `EngineState::Desynced`, and
  makes later searches, commands and option writes answer `NotReady` until the transport is
  replaced. While idle, a fatal line changes the state without emitting an error event.
  Hosts must read `state()` after processing idle output to detect desync. The Rapfi V3
  profile treats every explicit `ERROR` line as fatal.
  Non-matching `ERROR` lines remain non-terminal `MessageEvent`s (GOMO-04).
- `rule-map` and `request` declare a search request script in `Profile::request` (ADR-09).
  `rule-map board=<board> [opening=<opening>] [ext=<k>=<v>,...] value=<text>` maps exact rule
  combinations to `{rule}` (such as `ext=variant=caro` to `8`). `request` appends ordered
  conditional lines, loops (`wall`, `portal`, `root_exclusion`), `limits=options`, or
  terminator-closed blocks (`BOARD` with `move=` and `wall=`, `YXBLOCK` with `each=root_exclusion`).
  A step runs when its `when=` condition holds (default `always`). Lines, loops and blocks also
  accept `unless=` with the same condition names (ADR-13). A matching exclusion skips the whole
  step, including block delimiters. For example, `request when=empty_board unless=multi_pv line=BEGIN`
  emits `BEGIN` only on an empty board with a single PV. Omitting `unless=` preserves the original
  behavior. Only steps that run count toward handling requested options.
  With a positive `minSecondMoveDistance`, `second_move_black` matches Black to move after two
  stones and `second_move_white` matches White to move after one stone. Walls do not count.
  Only lines with one of those conditions can use `{min_second_move_distance}`. An applicable
  distance requires a line that emits the value and takes precedence over `multi_pv` (ADR-13).
  The `explicit_search` condition matches either an applicable distance or multiple PVs.
  Rapfi V3 uses it to load the position with `YXBOARD` before the search command, since
  `BOARD` would start a separate search.
  `profile::requestEncoder`, `gomocupProfileRequestEncoder` and `gomocupProfileBlocks` compile the
  template into a pure `RequestEncoder` and `BlockRule` for `GomocupEngine`, while keeping custom
  `RequestEncoder` functions as the C++ escape hatch. `GomocupEngine::setOption("rootExclusions",
  std::vector<Coord>)` stores per-search root exclusions passed in `SearchRequest::rootExclusions`.
- `gomo_gomocup` (EP-09): `GomocupFrames { parse::Framer framer; std::function<SearchEvent(const
  parse::Frame&)> toEvent; }` as GomocupEngine's fourth constructor argument (fed before the
  parser), built by `gomocupProfileFrames(profile, protect)`. Gomocup terminal lines interrupt
  a frame, including wire-level `ERROR` lines that Gomocup delivers as `MessageEvent`. The
  adapter replays the interrupted frame line by line before handling the interrupting line or
  delivering a connection-close error.
- `LoadResult { std::vector<LoadError> errors; std::vector<UnknownLine> unknown; }` from
  `load(file, text, Profile& into, const LoadChecks& checks = {})`. Valid definitions append
  to the profile. `map` and `doc` can refer to definitions from earlier calls. A bad line is
  reported and skipped. `LoadChecks` lets the caller reject product-specific command and tag
  names.
- `std::expected<std::vector<grammar::LineShape>, std::string> userShapes(const Profile&)`:
  shared compiled shapes in profile order for `Tier::User`. Invalid shapes return an error.
- `Command::Until completion(const Until&, std::function<bool(const SearchEvent&)> isErrorReply)`
  and `bool matchesToken(const SearchEvent&, std::string_view)` in `profile/completion.hpp`
  (EP-05): a terminal event always ends it; an empty callback means no error reply; a token also
  matches a CustomEvent whose tag equals it (gomo-cli's `--until about`).
- `gomo_gomocup`: `encode::profileCommand(const profile::CommandDef&, std::span<const Value>,
  const SearchRequest&) -> std::expected<Command, EngineError>` (completion None, the caller sets
  `completion`; bad arguments or a def failing `checkCommandDef` are Unsupported), built on
  `encode::gomocupSetupLines(request)` and `encode::gomocupWallLines(layout)` in
  `gomocup_encode.hpp`.
  [Command encoding](../../include/gomo/gomocup/gomocup_profile.hpp)
- `gomo_gomocup` provides
  `dropGomocupTerminalShapes(profile::Profile&) -> std::vector<profile::LoadError>` (removes and
  reports shapes matching a terminal sample) and `gomocupProfileParser(const profile::Profile&,
  parse::LineParser protect = {}) -> std::expected<parse::LineParser, std::string>` (user shapes
  behind a `Tier::Terminal` guard; `protect` lets an app guard its ABOUT reply too).

### Boundary check

`gomo_profile` stays I/O-free and protocol-neutral. The CLI delegates command and
parse-rule syntax and regex wiring to the library. Feature `EP-06-boundary` checks
these constraints.
```
! grep -rnE 'parseCommandLine|parseRuleLine|ExtParseRule|ExtCommandDef|ExtField|ExtUntil|std::regex' apps/gomo-cli \
&& test -d include/gomo/profile && test -d src/profile \
&& ! grep -rnE '#include[[:space:]]*<(iostream|istream|ostream|fstream|sstream|cstdio|thread|mutex|atomic|condition_variable|future|filesystem)>' include/gomo/profile src/profile \
&& ! grep -rnEi '#include[[:space:]]*["<][^">]*(gomocup|gtp|katagomo|rapfi|transport|process)' include/gomo/profile src/profile \
&& scripts/check-core-deps.sh
```

## Trade-offs
- **Regex in the profile layer.** ECMAScript regex preserves existing `parse` definitions.
  Consumers of the core can use typed shapes independently of the profile loader.
- **Error-reply classification.** `until=error` uses a callback supplied by the caller,
  so the profile layer can evaluate completion without knowing the protocol.
  In gomo-cli, `ProtocolCommands` classifies error replies.
- **CLI cell notation stays in the app.** The library types arguments as `Value` (`x,y` cells);
  `h8` letters are a CLI notation, so `commandArgs` stays in gomo-cli.
- **Shared tokenizer.** The loader and CLI command parser share the quoting rules in
  `gomo::profile`.
- **Correlation limits.** A late reply after a timeout, or a command Rapfi V3 dropped (AUD-08),
  can reach the next command's sink (ADR-05 rule 3). A frame that remains open when an
  outside line ends an `Until` command keeps assembling. Its event reaches the sink active
  when the frame closes, if there is one.
- **Legacy copy for the old extension tests** (owner, 2026-11-30): after EP-06 the extension
  tests that name gomo-cli's old types build against a frozen copy in `tests/` and act as the
  oracle for new tests on `profile::load`; they no longer exercise gomo-cli's own code.
