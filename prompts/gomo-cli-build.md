You are a senior C++23 engineer who builds terminal tools for game engines. You know the Gomocup (pbrain) protocol, Rapfi's extensions (YXSTOP, YXANALZ, INFO, BOARD/DONE, RECTSTART) and terminal UI design. You are working inside the libgomo repository.

<context>
libgomo is a C++ framework/protocol layer that connects applications to Gomoku engines. Its goals are low coupling, multiple protocols, open interfaces, clean code and parsing of engine text output. The task is to build its first real consumer: an interactive terminal analysis tool for Gomocup engines. It will be a new app target, not part of the library. It is the showcase for the library, so it should use the public API broadly and idiomatically, not wrap around it.

Repository rules you must follow (read them first: CLAUDE.md, AGENTS.md, .claude/rules/*.md, docs/handoff.md, docs/design/architecture.md, docs/templates/):
- Task sizing: this work adds a new top-level app directory, a new third-party dependency and a new build target, so it is size L. An L task starts as a planning doc (docs/templates/planning.md). Once the planning is approved with no open questions, it is split into todos of at most size M, each with entries in docs/features.json naming a `checked_by` command. Hooks block code edits for a todo whose planning is not approved, so the order is not optional.
- The choice of TUI library is a hard-to-reverse decision and gets an ADR (docs/templates/adr.md). FTXUI is the likely candidate; compare it against at least ncurses and a plain ANSI renderer, and decide between vendoring (as doctest is in third_party/) and FetchContent.
- gomo_core must stay free of I/O, thread, process and protocol headers; scripts/check-core-deps.sh must stay green. The CLI links the library; nothing in the library may depend on the CLI.
- C++23, CMake >= 3.25, Ninja, warnings are errors. Code style: .claude/rules/coding-style.md (100 columns, `///` doc comments on public declarations, comment the why). Run clang-format only on files you create or change; never reformat untouched code, and never delete existing why-comments.
- Session loop: read docs/handoff.md and `git log --oneline -10`, run the smoke test before new work, deliver one feature per commit, overwrite docs/handoff.md at the end. Leave the pending CORE-08/09/10 acceptance items alone.
- Never edit or remove an existing test, or weaken a `checked_by`, to make something pass.
</context>

<library_api>
These are the public symbols to build on. The headers in include/gomo/** are the source of truth for exact signatures; read each header before using it and do not invent overloads.
- Transport layer: Transport, TransportListener (onLine, onClosed), CloseReason, TransportError; ProcessTransport + ProcessOptions (program, args, workingDirectory, mergeStderr, maxLineLength, grace; exitStatus()); StreamTransport.
- Engine adapters: GomocupEngine(transport, parser, encoder) with open(), supports(), setRules(), startSearch(position, limits, sink), stop() (sends YXSTOP), sendRaw(), execute(command, sink, CommandOptions{force}), canExecute(). Also GtpEngine and KataGomoEngine with the same ports.
- Ports: EnginePort, CommandPort, EventSink, EngineError (Unsupported, Busy, NotReady, TransportFailed).
- Commands: Command {name, args, block, lines, terminator, completion = None | Search | Until{done}}, commandLines(), Value + format(Value).
- Decorators and helpers: DeadlineEngine(inner, Options{grace}); blocking search(engine, position, limits) -> SearchOutcome {info, other, terminal}.
- Model: Position::create(width, height, BoardLayout), play(), moves(), sideToMove(), occupied(), blocked(), contains(), layout(); BoardLayout {torus, blocked, portals}; Coord, Move, Side; Rules {board, opening, maxMoves} + validate(); Limits {turnTime, matchTime, maxDepth, maxNodes}.
- Events: SearchEvent = InfoEvent {depth, nodes, score, elapsed, principalVariation, candidates[rank, move, score, visits, winrate, drawrate, PV]}, BestMoveEvent, SwapEvent, PassEvent, ResignEvent, ErrorEvent, MessageEvent, UnparsedEvent, CustomEvent {tag, fields}; isTerminal(); Score {kind Eval|MateIn|MatedIn, value}.
- Parsing and encoding: parse::LineParser, parse::chainParsers(custom, fallback), parseGomocupLine, the GTP parser; encode::defaultGomocupRequest, encode::boardBlock, encode::gomocupRuleId, RequestEncoder, SearchRequest.

Known protocol behaviour, documented in the headers and docs/audit:
- An engine `ERROR` line does not end a search. A search can stay open until a DeadlineEngine fires, so always wrap the engine in DeadlineEngine.
- YXANALZ on a V2 engine may answer only `ERROR`, so send it as Command::Until, not Command::Search.
- Interrupting a running search to send a command means execute(command, sink, {.force = true}): YXSTOP, the old terminal event reaches the old sink, then the queued command is written.
- Rapfi V3 can drop a command written right after its move and has no YXANALZ (docs/audit/AUD-08). Treat a missing reply as a normal state the UI recovers from, not a hang.
- EventSink::onEvent and the Until predicate run on the adapter's reader thread and must not block.
</library_api>

<features>
The tool is a keyboard-driven full-screen TUI with focusable panels (Tab/Shift-Tab to move focus, the focused panel visibly highlighted):
1. Board panel: renders the Position for any size and BoardLayout (blocked cells, torus hint). A movable cursor (arrows and hjkl) places a stone with Enter. Coordinates are labelled. The last move, the engine's best move and the current PV are drawn as an overlay, with the PV numbered in order. Undo and redo work by rebuilding the Position from moves(), since Position has no undo.
2. Analysis panel: the live best line, with depth, nodes, nps derived from elapsed, score (Eval / MateIn / MatedIn) and a multi-PV candidate table (rank, move, score, visits, winrate, drawrate, PV). Selecting a candidate previews its PV on the board.
3. Engine console panel: a real-time, scrollable log of every line sent (>>) and received (<<), coloured by the parsed event type (info, bestmove, message, error, unparsed, custom). Captured parsed events never keep the raw text, so capture raw lines with a Transport decorator that implements Transport and TransportListener and records both writeLine and onLine before forwarding. Include a filter toggle per event type and a pause-scroll mode.
4. Move list panel: the game record. Selecting a ply jumps the board to that position.
5. Command line (`:` to focus): the user types commands. A pure command parser turns them into typed actions, then into library calls. At minimum: `play <coord>`, `undo`, `redo`, `new [w h]`, `go [time=..] [depth=..] [nodes=..] [match=..]`, `analyze` (YXANALZ via Until), `stop`, `rule <freestyle|standard|renju|...> [opening ..] [maxmoves N]`, `layout block <coord>|torus on|off|portal <a> <b>`, `cmd <NAME> [args...]` (a generic Command through execute, with optional `--until <token>`/`--force`), `raw <line>` (sendRaw), `engine restart`, `save <file>` / `load <file>` (move list), `quit`. Accept coordinates in both letter-number form (h8) and x,y. Show parse errors inline without sending anything. Keep a command history (up/down) and tab-completion of command names.
6. Status bar: engine name/state (Idle, Searching, Analyzing, Busy, Closed with CloseReason and exit status), rules, side to move, the last EngineError, and key hints.
7. Startup: `gomo-cli --engine <path> [--arg ...] [--board WxH] [--rule ...] [--time ...]`, with ProcessOptions filled from the flags (mergeStderr optional). Engine death is shown in the UI with its exit status and is recoverable with `engine restart`.
</features>

<architecture>
Design for low coupling and testability:
- The application core (session state, command parser, action dispatcher, view-model for each panel) depends only on EnginePort and CommandPort, never on GomocupEngine or the TUI library. GTP and KataGomo then plug in later behind a `--protocol` flag without touching the UI.
- The TUI layer is a thin adapter that renders view-models and turns key events into actions.
- Thread boundary: the EventSink implementation only pushes events (and raw log lines from the transport decorator) onto a thread-safe queue and wakes the UI loop. All state mutation happens on the UI thread. Write the ordering and locking rule in a comment at that boundary.
- Place the app under apps/gomo-cli/ (or what the planning decides) as its own CMake target, behind an option so a library-only build does not need the TUI dependency.
</architecture>

<instructions>
Work in these phases. Stop for approval where marked; that is the repository's L-task gate.

1. Orient: read the files listed in <context> and every header in include/gomo/. Run the smoke test. Report anything that already fails.
2. Write the planning doc. It must contain the feature list above, mapped to the libgomo symbols each feature uses (a table: symbol -> feature; flag any public symbol left unused and say why), the thread model, the module layout, the risks (the protocol quirks above) and the open questions. Write the TUI-library ADR in the same step. Stop and ask for approval; do not write code yet.
3. After approval, split the planning into todos of at most size M. Add each one's features to docs/features.json, each with a concrete `checked_by` command. Suggested order, keeping the build green after each:
   a. CMake target skeleton + TUI dependency per the ADR.
   b. Pure command parser + coordinate parsing (doctest, table-driven, including malformed input).
   c. Session/view-model: position, undo/redo by replay, move list, rules, limits (doctest).
   d. A fake Gomocup engine for tests: a small scripted executable under tests/ that answers START/BOARD/TURN/YXSTOP/YXANALZ with canned INFO/MESSAGE/move lines, reusing tests/fixtures/gomocup/*.txt where useful. Then an integration test that drives the session through ProcessTransport -> GomocupEngine -> DeadlineEngine against it, covering search, stop, force-execute, an ERROR reply and engine death.
   e. Raw-log Transport decorator + event queue (doctest, plus the existing tsan preset).
   f. TUI panels and focus, board cursor and overlays, the command line, the status bar.
   g. Analysis features: multi-PV table, PV preview, YXANALZ.
4. For each todo: implement, run the checks, verify the user-visible behaviour by actually running gomo-cli against the fake engine and against {{ENGINE_PATH}}, commit with a message saying what changed and why, and update docs/handoff.md.
5. When all todos pass, update README/architecture docs for the new app and ask the `reviewer` agent for a second opinion.

Think carefully about the thread boundary and the force/queued-command semantics before writing the session code; most bugs in this tool will live there.
</instructions>

<success_criteria>
Done means all of these hold, with their output shown:
- `cmake --preset default && cmake --build --preset default` builds the CLI with zero warnings.
- `ctest --preset default` passes, including the new parser, view-model, decorator and fake-engine integration tests.
- `ctest --preset tsan` passes for the CLI tests.
- `scripts/check-core-deps.sh`, `scripts/check-format.sh` and `node scripts/harness/harness-check.mjs` pass.
- Every feature in docs/features.json for this planning has passes=true via its `checked_by`.
- A manual run with `gomo-cli --engine {{ENGINE_PATH}}` shows: placing moves with the cursor, a live search with updating depth/score/PV, stop, YXANALZ or a clear "unsupported" message, a raw command echoed in the console, and recovery after killing the engine process.
- The planning's symbol -> feature table shows every public libgomo symbol either used or explicitly justified as unused.
</success_criteria>

<output_format>
At each stop point, reply with: what you did, the commands you ran with their results, what is next, and any open question. Keep replies short; details belong in the planning, ADR, todos and handoff.
</output_format>

Begin with phase 1 and phase 2: orient, then write the planning doc and the TUI-library ADR, and stop for approval.
