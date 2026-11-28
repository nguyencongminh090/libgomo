---
id: gomo-cli
type: planning
size: L
status: approved
owner: claude
created: 2026-11-28
supersedes: []
links: [ADR-03-cli-tui-library, ADR-02-extensible-engine-commands, AUD-03-deadline-in-decorator, AUD-08-rapfi-extension-findings]
---
# gomo-cli: an interactive terminal analysis tool for Gomocup engines

Size L: a new top-level app directory, a new third-party dependency (ADR-03) and a new build
target and preset option. Headers read on 2026-11-28 (`include/gomo/**`, 25 files).

## Goal

The first real consumer of libgomo: a keyboard-driven full-screen TUI that talks to a Gomocup
engine (Rapfi first) through the public API only. It is the library's showcase, so it uses the
ports (`EnginePort`, `CommandPort`), the decorator (`DeadlineEngine`), the extension points
(`RequestEncoder`, `LineParser`, `Command`) and the transports idiomatically, without wrapping
around them.

### Features

| # | Feature | What the user sees |
|---|---|---|
| F1 | Board panel | Position of any size and `BoardLayout` (blocked cells, torus hint). Cursor (arrows, hjkl), Enter places a stone. Labelled coordinates. Overlay: last move, engine best move, current PV numbered in order. Undo/redo rebuilds the Position from `moves()`. |
| F2 | Analysis panel | Live best line: depth, nodes, nps (nodes / elapsed), score (Eval, MateIn, MatedIn), multi-PV table (rank, move, score, visits, winrate, drawrate, PV). Selecting a row previews its PV on the board. |
| F3 | Engine console | Scrollable log of every line sent (`>>`) and received (`<<`), coloured by parsed event type (info, bestmove, message, error, unparsed, custom). Per-type filter toggles, pause-scroll mode. Raw lines come from a Transport decorator. |
| F4 | Move list | The game record; selecting a ply jumps the board to that position. |
| F5 | Command line | `:` focuses it. Commands: `play <coord>`, `undo`, `redo`, `new [w h]`, `go [time=..] [depth=..] [nodes=..] [match=..]`, `analyze`, `stop`, `rule <freestyle\|standard\|renju> [opening free\|swap1\|swap2] [maxmoves N]`, `layout block <coord>\|torus on\|off\|portal <a> <b>`, `cmd <NAME> [args...] [--until <token>] [--force]`, `raw <line>`, `engine restart`, `save <file>`, `load <file>`, `quit`. Coordinates as `h8` or `x,y`. Parse errors shown inline, nothing sent. History (up/down), tab completion of command names. |
| F6 | Status bar | Engine name and state (Idle, Searching, Analyzing, Busy, NoAnswer, Closed with CloseReason and exit status), rules, side to move, last EngineError, key hints. |
| F7 | Startup | `gomo-cli --engine <path> [--arg ...] [--cwd dir] [--stderr] [--board WxH] [--rule ...] [--time ...] [--grace ms]`. ProcessOptions filled from the flags. Engine death is shown with its exit status; `engine restart` recovers. |
| F8 | Extension file | `--ext <file>`: developer-defined commands, parse rules (regex -> CustomEvent) and rule/layout extension keys, without rebuilding (section "Extension file"). |

`go` searches and shows the best move as an overlay; it does not play it. `play best` (and the
key `p` on the board) plays the shown best move. An analysis tool must not change the game on
its own.

## Non-goals

- GTP and KataGomo in v1. The app core is protocol-neutral so they plug in behind `--protocol`
  later (one wiring file each); that is a backlog todo, not part of this planning. No real GTP or
  KataGomo engine has ever been run (handoff), so they could not be verified here anyway.
- Changing any library header or behaviour. If the CLI finds a library bug it becomes its own
  todo with a fix-log entry.
- Windows. `ProcessTransport` is POSIX-only; the CLI target is built only `if(UNIX)`.
- Built-in knowledge of Caro or other engine-specific rules: they come from an extension file
  (F8), not from code.
- Compiled or dynamically loaded plugins (owner chose the extension file, 2026-11-28).
- Mouse support, themes, config files.

## Constraints

- `gomo_core` stays free of I/O, thread, process and protocol headers;
  `scripts/check-core-deps.sh` stays green. Nothing in `include/`, `src/` or the library CMake
  targets references `apps/` (new check, see Acceptance).
- C++23, CMake >= 3.25, Ninja, warnings as errors on every CLI target. FTXUI is a SYSTEM include
  and is not compiled with `gomo_enable_warnings`, so its own warnings do not fail our build.
- `cmake --preset default` must build the CLI (success criterion), while a library-only consumer
  must not need FTXUI: option `GOMO_BUILD_CLI` defaults OFF in `CMakeLists.txt` and the `default`
  preset sets it ON (`tsan` inherits it). Vendoring (ADR-03) keeps that preset offline.
- Format and length checks widen to `apps/` (`check-format.sh`, `check-line-length.sh`);
  `check-doc-comments.sh` also runs on `apps/gomo-cli/core`. `third_party/` stays excluded.
  Widening a check is allowed; nothing is narrowed.
- Session loop: one feature per commit, the pending CORE-08/09/10 acceptance items are not
  touched, no existing test is edited.

## Library symbol map

Every public symbol in `include/gomo/**` and where the CLI uses it. Layer: **C** app core,
**W** protocol wiring, **U** TUI, **T** CLI tests only. Unused symbols are justified below the
table.

| Symbol (header) | Layer | Feature / use |
|---|---|---|
| `Coord`, `Move` (coord) | C | F1 cursor, F4 move list, F5 coordinate parsing |
| `Side`, `opposite` (side) | C | F1 stone glyphs, F6 side to move, `boardBlock` colour after replay |
| `Position::create`, `kMaxSide` | C | F5 `new [w h]` (bounds message from kMaxSide), undo/redo replay, `load` |
| `Position::play`, `moves`, `sideToMove` | C | F1 Enter, F4, undo/redo by replaying `moves()` prefix |
| `Position::width/height/contains/occupied/blocked/layout` | C | F1 rendering, cursor clamping, F5 validation before sending |
| `Position::operator==` | T | session tests (replay gives an equal position) |
| `PositionError` | C | F5 inline errors (OutOfBounds, Blocked, Occupied, InvalidBoardSize) |
| `BoardLayout` (torus, blocked, portals) | C | F5 `layout ...` rebuilds the position with a new layout; F1 draws it |
| `BoardLayout::extensions` | C, W | F8 `layout key=value` / `ext layout`; encoder sends `INFO key value` |
| `BoardRule`, `OpeningRule`, `Rules` | C | F5 `rule ...`, F6 status |
| `Rules::extensions` | C, W | F8 `rule key=value` / `ext rule`; encoder sends `INFO key value` |
| `RulesError`, `validate` | C | F5 `rule ... maxmoves 0` -> inline error before `setRules` |
| `Limits` | C | F5 `go time= depth= nodes= match=`, F7 `--time` |
| `EngineError` | C | F6 last error; Busy / Unsupported / NotReady / TransportFailed messages |
| `EventSink` | C | one request sink per request, pushes onto the event queue |
| `EnginePort::supports`, `setRules` | C | F5 `rule` (Unsupported shown inline) |
| `EnginePort::startSearch` | C | F5 `go`, F7 start-up search with `--time` |
| `EnginePort::stop` | C | F5 `stop`, key `s` |
| `EnginePort::sendRaw` | C | F5 `raw <line>`, the Until cancel nudge |
| `Command`, `None`, `Search`, `Until`, `Completion` | C, W | F5 `cmd` (None, `--until` -> Until), W builds YXANALZ (Until) and ABOUT (Until) |
| `commandLines` | C | F5 `cmd` preview echoed in the console before sending |
| `CommandOptions{force}` | C | F5 `cmd --force`, `analyze` while searching |
| `CommandPort::execute`, `canExecute` | C | F5 `cmd`, `analyze`; canExecute gives the inline "cannot express" error |
| `Value`, `format` | C, W | `cmd` args (int, coord, string), CustomEvent fields in the console |
| `SearchEvent`, `isTerminal` | C | state machine: a terminal event ends the request |
| `InfoEvent`, `Candidate`, `Score` | C | F2 table, F1 PV overlay and preview |
| `BestMoveEvent` | C | F1 best-move overlay, `play best` |
| `SwapEvent`, `PassEvent`, `ResignEvent` | C | F2/F6 shown as the search result ("engine swaps", "passes", "resigns") |
| `ErrorEvent` | C | F6 + F3 (timeout "engine did not answer", connection closed, illegal move) |
| `MessageEvent`, `UnparsedEvent` | C | F3 colours; Until predicate ends YXANALZ on an `ERROR` message |
| `CustomEvent` | W, C | W parser turns the `ABOUT` reply into `CustomEvent{"about", name, version}` -> F6 engine name; F8 parse rules |
| `SearchRequest`, `RequestEncoder`, `EncodedRequest` | W | layout-aware Gomocup encoder (Open question 2) |
| `encode::defaultGomocupRequest` | W | the encoder delegates to it for a default layout |
| `encode::gomocupRuleId`, `encode::boardBlock` | W | the layout encoder (walls as `x,y,3`, YXBOARD/BOARD) |
| `parse::LineParser`, `parse::chainParsers`, `parse::parseGomocupLine` | W | engine parser = chainParsers(extension rules + aboutParser, parseGomocupLine); the raw-log decorator runs the same parser to colour each line |
| `GomocupEngine` (+ `open`) | W | the adapter behind EnginePort and CommandPort |
| `DeadlineEngine`, `DeadlineEngine::Options` | W | always wraps the adapter; F7 `--grace` |
| `search`, `SearchOutcome` | T | the fake-engine integration test checks the stack outside the UI (it blocks, so never on the UI thread) |
| `Transport`, `TransportListener` | W | the raw-log decorator implements both |
| `CloseReason`, `TransportError` | W, C | F6 Closed state, F7 start-up failure message |
| `ProcessTransport`, `ProcessOptions` (all fields), `exitStatus` | W | F7; `exitStatus()` read inside `onClosed` (valid there per header) |
| `StreamTransport`, `StreamTransportOptions` | T | decorator unit tests over string streams |
| `GtpEngine`, `setAnalyze`, `encode::defaultGtpRequest` | — | unused, see below |
| `KataGomoEngine`, `encode::defaultKataGomoRequest` | — | unused, see below |
| `parse::GtpResponseHeader`, `parseGtpResponseHeader`, `GtpPass`, `GtpResign`, `GtpVertex`, `parseGtpVertex`, `formatGtpVertex`, `parseGtpAnalyzeLine` | — | unused, see below (Open question 3 may use parseGtpVertex/formatGtpVertex) |

Unused, and why:

- **GTP and KataGomo adapters, encoders and GTP parsers**: non-goal for v1. The core depends only
  on the ports, so `--protocol gtp|katagomo` is a new wiring file, not a UI change. Recorded as a
  backlog todo after approval.

## Module layout

```
apps/gomo-cli/
  CMakeLists.txt
  core/   -> gomo_cli_core (STATIC). Links gomo::core, Threads. No FTXUI, no gomo/gomocup,
             gomo/process, gomo/gtp, gomo/katagomo include.
    coord_notation   h8 <-> Coord, x,y <-> Coord
    command_parser   text -> Action (std::variant of typed actions) or ParseError{column, text}
    cli_args         argv -> Config (pure, testable)
    game             Position + move list + cursor ply, undo/redo by replay, layout, save/load
    session          state machine, request bookkeeping, Action -> EnginePort / CommandPort
    event_queue      thread-safe queue of EngineEvent / RawLine / Closed, with a wake callback
    protocol         interface ProtocolCommands { analyze(Position) -> optional<Command>; ... }
    extension_file   F8 line format -> validated definitions (commands, parse rules, ext keys)
    view_models      BoardView, AnalysisView, ConsoleView, MoveListView, StatusView (plain data)
  wiring/ -> gomo_cli_engine (STATIC). Links gomo_cli_core, gomo::gomocup, gomo::engine,
             gomo::process, gomo::parse.
    raw_log_transport  Transport + TransportListener decorator (protocol-neutral)
    engine_stack       ProcessTransport -> RawLogTransport -> GomocupEngine -> DeadlineEngine
    gomocup_protocol   layout + extension encoder, YXANALZ / ABOUT commands, ABOUT parser,
                       F8 definitions -> Command / regex LineParser
  tui/    -> gomo-cli (executable). Links gomo_cli_engine, FTXUI. Renders view-models, maps keys
             to Actions, posts the wake event.
tests/cli/            doctest suites for core and wiring (inside the existing check globs)
tests/fake_engine/    fake_gomocup.cpp: scripted Gomocup engine executable for integration tests
```

The core never names `GomocupEngine` or FTXUI. A `scripts/check-cli-deps.sh` (new) proves it, and
that no library file mentions `apps/`. The TUI is a thin adapter: it reads view-models and emits
Actions; all behaviour is in the core and is unit-tested there.

## Thread model

Threads: the **UI thread** (FTXUI loop), the **reader thread** of ProcessTransport (engine
lines, adapter callbacks, a queued force command's write), the **watchdog thread** of
DeadlineEngine (YXSTOP at the deadline, the timeout ErrorEvent).

Rule written at the boundary (`event_queue.hpp`):

1. All session state is owned and mutated by the UI thread only. Engine callbacks never touch
   it.
2. The reader and watchdog threads only push onto the event queue: `EngineEvent{generation,
   requestId, SearchEvent}`, `RawLine{generation, direction, text, kind}`, `Closed{generation,
   reason, exitStatus}`. Then they call `wake()`.
3. The queue mutex is a leaf lock: nothing else is locked while it is held, no callback runs
   under it, `wake()` is called after it is released. `wake()` must not block (FTXUI
   `ScreenInteractive::PostEvent`; ADR-03 checks its thread safety).
4. Order: one queue, push order. The decorator pushes `RawLine(<<)` **before** forwarding the line
   to the adapter, so the line precedes its event. It pushes `RawLine(>>)` before the inner
   write, so `>> YXSTOP` precedes the move it causes. A write from any thread (UI, reader for a
   queued command, watchdog for YXSTOP) goes through the decorator.
5. The UI drains the whole queue on each wake and on each frame, then renders once.
6. Sink lifetime: one `RequestSink{requestId}` per request, owned by the engine stack until the
   stack is destroyed, never freed when its terminal event is dequeued. A late event (after a
   timeout or a force) then never reaches freed memory. The cost is a few bytes per request.
7. Until predicates run on the reader thread: they read only the event and an
   `std::atomic<bool> cancel` owned by their RequestSink.
8. `generation` counts engine stacks. After `engine restart` the UI drops queued items of an old
   generation.

Teardown and restart (UI thread): `transport.close()` first (blocks until the child is reaped:
stdin close, then up to 2 x `grace`, 800 ms by default; the status bar shows "restarting"), then
destroy DeadlineEngine (joins the watchdog, safe once no events arrive), GomocupEngine, the
decorator, ProcessTransport, the sinks. Accepted: up to about 1 s of UI freeze on restart.

### Request state machine (core, UI thread)

States: `Idle`, `Searching{id}`, `Analyzing{id}`, `Command{id}`, `Stopping{id}`, `NoAnswer`,
`Closed{reason, exit}`; plus `pending{id}` for a force-queued command.

- `go` while Idle -> `startSearch`; Busy from the library is shown, never retried in a loop.
- `stop` while Searching/Analyzing -> `stop()` -> Stopping until the terminal event of that id.
- Force (`analyze` or `cmd --force` while Searching): `execute(cmd, sinkB, {.force = true})`.
  The library sends YXSTOP, delivers the old terminal event to sinkA, then writes B. The UI keeps
  `pending = B`; when A's terminal event is dequeued it moves to B's state instead of Idle. A's
  best move is shown but not played. If A times out instead, B gets ErrorEvent right after the
  timeout error (DeadlineEngine contract) and the state becomes NoAnswer.
- `NoAnswer`: a timed-out engine that never answers stays Busy in the library (AUD-03). The status
  bar says "engine did not answer: engine restart".
- `Closed`: from the decorator's `onClosed` with `exitStatus()`. Running sinks get ErrorEvent
  from the adapter. Only `engine restart`, `save`, `quit` and local board commands work.

## Risks (protocol quirks)

| Risk | Mitigation |
|---|---|
| An engine `ERROR` line does not end a search (GOMO-04). | Always wrap in DeadlineEngine; `go` without `time=` uses the `--time` default (Open question 6). |
| YXANALZ on V2 may answer only `ERROR`; V3 has no YXANALZ (AUD-08). | Sent as `Until`. Predicate: done on a terminal event, on a MessageEvent starting `ERROR` (shown as "YXANALZ unsupported"), or when `cancel` is set. |
| YXSTOP does not end an Until whose engine is idle; DeadlineEngine gives commands no deadline. | `stop` on an Until sets `cancel` and sends a nudge (`sendRaw("ABOUT")`): during an Until every line reaches the predicate (`gomocup_engine.cpp:110-118`, read 2026-11-28), so the next line ends it. Last resort: `engine restart`. |
| Rapfi V3 can drop a command written right after its move and keep its arguments (AUD-08). | A missing reply is a normal state: Until can be cancelled as above; `cmd` (None) needs no reply. Console shows what was sent. |
| A force write happens on the reader thread. | Every write goes through the decorator, which only pushes and forwards (rule 4). |
| GomocupEngine drops lines outside a search (no sink). | The console reads raw lines from the decorator, which runs the same LineParser for the colour; nothing depends on adapter events for logging. |
| `defaultGomocupRequest` refuses any non-default layout. | Open question 2 (layout encoder in the wiring layer). |
| EventSink and Until run on the reader thread and must not block. | They only push to the leaf-locked queue. |
| A slow or stuck UI drain grows the queue. | Bounded console history (ring of 10 000 lines); events are small. |
| Rapfi FLIPY_X coordinate mode swaps w,h. | Not handled (library limit); documented in the help text. |

## Options

- TUI library: FTXUI vs ncurses vs plain ANSI; vendored vs FetchContent. Decided in ADR-03.
- Fake engine: a C++ executable under `tests/fake_engine/` (no interpreter dependency, built and
  run by ctest) vs a shell script. C++ chosen: it can sleep, stay silent, crash with an exit code
  and replay `tests/fixtures/gomocup/*.txt` deterministically.
- Event delivery: one queue for everything (chosen; total order across raw lines and events) vs
  separate queues per source (loses the `>>`/`<<`/event order the console needs).

## Decision

FTXUI, vendored (ADR-03). The module layout, thread model and state machine above. Todos, each at
most M, built in this order with the build green after each (codes `CLI-NN`, domain added to
`harness.json`):

| Todo | Scope | Main `checked_by` |
|---|---|---|
| CLI-01 | `GOMO_BUILD_CLI` option + preset, vendored FTXUI, empty three-target skeleton, `gomo-cli --version`, `scripts/check-cli-deps.sh`, widened format/length checks, `docs/design/gomo-cli.md` from this planning | `cmake --preset default && cmake --build --preset default && scripts/check-cli-deps.sh && build/default/apps/gomo-cli/gomo-cli --version` |
| CLI-02 | coord notation, command parser, cli args (table-driven doctest incl. malformed input) | `ctest --preset default -R cli_parse` |
| CLI-03 | game model: undo/redo by replay, move list jump, layout rebuild, rules/limits, save/load | `ctest --preset default -R cli_game` |
| CLI-04 | raw-log Transport decorator + event queue (doctest over StreamTransport; tsan) | `ctest --preset default -R cli_queue && ctest --preset tsan -R cli_queue` |
| CLI-05 | fake Gomocup engine + session integration through ProcessTransport -> GomocupEngine -> DeadlineEngine: search, stop, force, ERROR reply, timeout/NoAnswer, engine death, restart | `ctest --preset default -R cli_session && ctest --preset tsan -R cli_session` |
| CLI-06 | TUI shell: panel layout, focus (Tab/Shift-Tab), board panel with cursor and overlays, move list | `ctest -R cli_tui_board` (FTXUI renders to a string screen, snapshot-checked) |
| CLI-07 | console panel (colours, filters, pause), command line (history, completion), status bar | `ctest -R cli_tui_console` |
| CLI-08 | analysis panel, multi-PV table, PV preview, YXANALZ, live Rapfi run recorded in `docs/reports/` | `ctest -R cli_tui_analysis` + report |
| CLI-09 | F8 extension file: format + validation (core doctest), wiring to Command / parser / encoder, `ext` commands, a sample `apps/gomo-cli/examples/rapfi.ext` run against Rapfi V2 | `ctest --preset default -R cli_ext` |
| CLI-10 | README, architecture doc, reviewer pass | `scripts/check-format.sh && node scripts/harness/harness-check.mjs` |

Each todo's features go into `docs/features.json` after approval, with the forbidden
dependencies (`check-cli-deps.sh`) named in CLI-01 per the module-architecture rule.

### Owner answers (2026-11-28)

- **Engine binary**: Rapfi V2, `../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` (has YXANALZ),
  passed by path since `pbrain-rapfi` is not on PATH.
- **Layout and search**: option A. The wiring layer adds a layout-aware RequestEncoder (START,
  INFO WALL / TORUS / YXPORTAL, `x,y,3` walls in the board block, built from `gomocupRuleId` and
  `boardBlock`, as in `tests/gomocup/gomocup_encode_test.cpp:62-85`). An ERROR reply from V2 is
  shown in the UI.
- **Coordinate notation**: column letters a, b, ... including `i`, row 1 at the bottom (`h8` is
  (7,7) on 15x15), `aa`, `ab`... past 26 columns; `x,y` is 0-based, origin top-left, as in the
  core and `format(Coord)`.
- **Working directory**: `--cwd <dir>`, defaulting to the engine binary's directory.
- **Default limit**: `--time` defaults to 5000 ms; `go time=0` means no limit, stop by hand.
- **Save/load**: the file is a script of CLI commands (`new 15 15`, `rule ...`, `layout ...`,
  `ext ...`, `play h8` ...). `load` runs it through the command parser with a whitelist of board
  commands (no `go`, `cmd`, `raw`, `engine`, `quit`), so size, rules, layout and extensions
  survive.
- **New requirement: extensions**, as an extension file (below).

## Extension file (F8)

Developers try new engine functions, or a protocol variant, without rebuilding gomo-cli:
`gomo-cli --engine ... --ext my-engine.ext` (repeatable). It is a line format read by the same
tokenizer as the command line, so no TOML or other parser dependency is added. `#` starts a
comment. Three kinds of line:

```
# A new command: becomes a CLI command with tab completion, sent through CommandPort::execute.
command vcf  name=YXVCF  block=position  terminator=DONE  until=terminal|error  force=yes
command info-thread  name="INFO VCTHREAD"  args=int        # `:info-thread 2` -> INFO VCTHREAD 2

# A parse rule: tried before parseGomocupLine (chainParsers); a match becomes a CustomEvent.
parse realtime  regex="^MESSAGE REALTIME (\w+) (\d+),(\d+)"  fields=kind:string,x:int,y:int

# Rule and layout extensions: stored in Rules::extensions / BoardLayout::extensions; the
# wiring encoder sends each as `INFO <key> <value>` after START (format(Value)).
rule   caro=8
layout cross_portal=1
```

- `command`: `name` (head line), optional `args` types (int, double, bool, coord, coords,
  string) parsed from what the user types, `block=position` (the moves as `x,y,c` via
  `boardBlock`, walls as `x,y,3`) or none, `terminator`, `until` = `none` (None), `terminal`
  (Search), or a list of `terminal`, `error`, `custom:<tag>`, `token:<text>` (Until, also ended
  by `stop` through the cancel flag). `force=yes` allows `--force` by default. Checked with
  `canExecute` at load; an invalid line is reported with its file and line number and the CLI
  starts without it.
- `parse`: `std::regex` (ECMAScript) on the whole line; capture groups map to typed `fields`
  (`Value`). The CustomEvent tag is the rule name. Shown in the console (colour `custom`) and in
  the analysis panel's "custom" area. A rule must not match a move line: it can only produce a
  non-terminal CustomEvent, so it cannot end a search (LineParser contract); the loader rejects
  a regex that matches `7,7`.
- `rule` / `layout`: `key=value` entries, Value type inferred (int, double, bool, coord, string).
  Also settable at runtime: `ext rule <key> <value>`, `ext layout <key> <value>`, `ext clear`.
  `supports()` accepts them because the wiring installs a custom encoder.
- Core vs wiring: the file format and its validation are pure core code (doctest, table-driven,
  malformed lines). Turning a definition into `Command`, a `LineParser` and encoder lines is
  wiring. The core still never names a protocol.

## Open questions

(none)

