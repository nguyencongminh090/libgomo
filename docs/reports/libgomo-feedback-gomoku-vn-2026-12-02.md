# libgomo feedback for gomoku-vn (2026-12-02)

Author: libgomo maintainer. Basis: a read of the repository at `517f387` (public headers,
`src/gomocup/gomocup_encode.cpp`, `src/parse/gomocup_parser.cpp`, `features/*/planning.md`,
`docs/audit/AUD-08-rapfi-extension-findings.md`, `docs/features.json`, `docs/handoff.md`).
I did not build the project or run any test for this review. I did not read
`docs/reports/repo-quality-2026-12-02.md`, `docs/design/*` or the profile loader source, so
statements about them rest on headers and the handoff only.

**Summary.** The core types and the Gomocup/Rapfi parsing are strong. Running inside a Web Worker
is not possible today: the adapter, the transport contract and `DeadlineEngine` all assume threads,
and there is no C API or Emscripten build. Rules beyond plain gomoku can be expressed in the model
but the default encoder refuses them, so you would write a `RequestEncoder`.

---

## 1. Running in a browser: **missing** (planning only)

- **C API:** none. `features/language-bindings/planning.md` is a draft, its Options and Decision
  sections are empty. Open question there: which binding first.
- **WASM build:** no Emscripten preset or target. The planning notes that C++23 and `std::expected`
  with Emscripten's libc++ are unverified. I have not verified it either.
- **Driving without threads:** not supported.
  - `TransportListener::onLine` is documented as coming from a reader thread.
  - `GomocupEngine` writes lines while holding `writeMutex_`. `features/single-thread-event-model`
    states that a transport answering synchronously inside `writeLine` can deadlock. A Worker calling
    `sendCommand` and getting output inside that call is exactly this case.
  - `DeadlineEngine` creates its own `std::thread` (watchdog).
  - `gomo_transport` and `gomo_engine` require `Threads`.
  - `gomo_core` is thread-free (`scripts/check-core-deps.sh`). `gomo_parse` and `gomo_gomocup`
    should compile single-threaded, but nobody has tried it.
- **Events to JavaScript:** no mechanism. Today it is the virtual `EventSink::onEvent`, called on the
  adapter's thread. gomo-cli has its own `EventQueue`; it is not in the library.
- **`.wasm` size:** I have no measurement and will not guess.
- **Size spike first?** Yes. A spike (size S, labelled as a spike, only the measurement is kept):
  `emcmake` build of `gomo_core`, `gomo_parse`, `gomo_gomocup` with `-Oz`, report size raw and
  gzip/brotli, confirm `std::expected` compiles, list which headers pull in threads or iostream.
  It answers the two biggest risks (toolchain, size) before any L-size work.

## 2. Rules beyond plain gomoku: **partly supported**

Expressible in the model; the default Gomocup encoder refuses most of it.

| Need | Today |
|---|---|
| Caro (RULE 8) | `Rules::extensions["caro"] = 8` is representable (used in `tests/cli/game_test.cpp`). `BoardRule` has no Caro. `gomocupRuleId` returns only 0/1/4/5/6. `defaultGomocupRequest` returns `Unsupported` for non-empty `extensions`, so `INFO rule 8` needs a custom `RequestEncoder`. AUD-08: Rapfi V2 does not know id 8 and silently falls back to freestyle after an ERROR. |
| Rectangular boards | Supported: `Position::create(w,h)`, default encoder sends `RECTSTART w,h`. V2 always refuses RECTSTART with `ERROR`, which does not end a search (GOMO-04), so the search hangs until a deadline. `FLIPY_X` swaps w/h and is not handled. |
| Walls | `BoardLayout::blocked`, emitted as `INFO WALL x,y` (`gomocupSetupLines`) or `x,y,3` lines in a board block (`gomocupWallLines` + `boardBlock(extra)`). Default encoder refuses a non-default layout. |
| Portals | `BoardLayout::portals` becomes `INFO YXPORTAL x1,y1 x2,y2`. AUD-08: Rapfi V3 rejects portals on rectangular boards; a `BOARD` block does not clear portals. |
| Torus | `BoardLayout::torus` becomes `INFO TORUS 1`. |
| First-move zones | `YXBLOCK` appears only in AUD-08, with no typed model. `Command` has `block` and `terminator`, so a `YXBLOCK ... DONE` can be sent via `CommandPort::execute`, but as a separate command outside the search script. YXBLOCK survives `START`; only `YXBLOCKRESET` or `YXBLOCKUNDO` clear it. |
| STRENGTH, STYLE, MAX_NODE, THREAD_NUM, SHOW_DETAIL | `Rules::extensions`/`layout.extensions` emitted as `INFO <key> <value>` by `gomocupSetupLines`, or `setterCommand`. No schema, type or range. `MAX_NODE` also exists as `Limits::maxNodes`. |

Design gaps:
- `Rules::extensions` carries both rules (caro) and engine settings (STRENGTH). They change on
  different cycles (per game vs per search). Planning `engine-capabilities-options` asks whether to
  split them; undecided.
- Walls have two wire forms (`INFO WALL`, `x,y,3` in a block). AUD-08: a block is the only source of
  truth for walls (a block without `c=3` clears them). The encoder must pick one; there is no model
  for "position-dependent block content".

## 3. Engine quirks: **missing**

- **One command per call, blocks stay whole:** `Transport::writeLine` sends one line and rejects
  embedded newlines (`InvalidLine`). A `BOARD ... DONE` block is many `writeLine` calls. A JS
  transport over Rapfi WASM would have to buffer until `DONE` itself, which makes the transport
  protocol-aware. Proposal: `Transport::writeBlock(span<const string>)` (default: sequential
  `writeLine`), used by adapters for blocks. The adapter already serialises a whole script under its
  write lock, so only the transport surface is missing.
- **No stop on some builds:** `EnginePort::stop()` says an engine that cannot interrupt lets the
  search run on. That is true today for the GTP/KataGomo adapters (AUD-02). There is no capability
  flag, so an application cannot know in advance. Needs `canStop` in the capability set
  (`engine-capabilities-options`, not designed yet).
- **Respawn:** missing. `GomocupEngine::open()` works once, its destructor closes the transport,
  `Transport::start` a second time returns `AlreadyStarted`, and `DeadlineEngine` holds a reference
  to its inner engine. There is no restart or factory concept.
- **Desynchronised stream:** `ERROR Unknown command: n` arrives as `ErrorEvent`, which the Gomocup
  adapter turns into a non-terminal `MessageEvent` (GOMO-04). The search then waits for a deadline
  and nothing marks the engine as broken. AUD-08 adds that Rapfi V3 silently drops commands sent
  while `thinking` is true, and leaves the dropped command's arguments in its input. Needed: a
  "desynchronised" state; the profile should be able to declare certain error patterns fatal.
- **Profile:** `include/gomo/profile/profile.hpp` models extra commands (`CommandDef`, `Until`) and
  output shapes. I found nothing that declares quirks ("one command per call", "no YXSTOP"). That
  belongs in the capabilities work. Loader not inspected.
- **`message_mode ucilike`:** parser has a `message-ucilike` shape and fixture
  `tests/fixtures/gomocup/rapfi-ucilike-partial.txt` exists. I did not open the fixture.

## 4. Search results: **partly supported**

`InfoEvent`: `depth`, `nodes` (search total), `score`, `elapsed`, `principalVariation`,
`candidates[]`. `Candidate`: `rank` (1 = best), `move`, `score`, `visits`, `winrate`, `drawrate`,
`principalVariation`. Multi-PV ranked lines are parsed (GOMO-07, GTP-07).

Missing or weak:
- **Perspective:** `Score` is from the side to move, but `InfoEvent` does not say who that is. Black
  view must be computed by the app from `Position::sideToMove()` at search start.
  `Candidate::winrate` is "perspective as reported by the engine", not normalised; I did not verify
  what Rapfi reports.
- **Mate scores:** `Score::Kind::MateIn`/`MatedIn` exist. I did not verify how Rapfi prints mate
  scores or that the parser maps them. Check against real fixtures before relying on it.
- **Per-iteration snapshots:** none. `detailed-search-analysis` says the framework does not guess
  iteration boundaries. Aggregation is `library-use-case-layer` (draft). Keep your own collector for
  now.
- **Requesting N lines:** no field on `Limits` or `SearchRequest`. Today needs `sendRaw`, a custom
  encoder, or `YXNBEST N` by hand (stated in `engine-capabilities-options`).
- No `seldepth`, `stdev`, `prior` (explicit non-goals).

## 5. Search control: **partly supported**

- **Limits:** `turnTime`, `matchTime`, `maxDepth`, `maxNodes` map to `timeout_turn`,
  `timeout_match`, `max_depth`, `max_node`. No difficulty, strength, style, thread count or PV count
  per search.
- **Per-purpose configuration:** only `setRules` (stored for later searches) plus `Limits`. Use a
  `RequestEncoder` per purpose or `setterCommand` before the search. No "search preset".
- **Deadline:** `DeadlineEngine`. At `turnTime + grace` it calls `stop()`; one more `grace` later it
  delivers `ErrorEvent{"engine did not answer"}` and the engine owes an answer (`NotReady` after,
  GOMO-06). Default grace 2000 ms. For WASM: it needs a thread, and on a single-thread Rapfi the
  `stop()` step is useless, so only the timeout branch remains (the app must kill the worker).
- **Stop/cancel:** `stop()` exists and Gomocup then delivers the best move so far. No separate
  cancel that discards the result.
- **Slow engine / reliability:** the handoff of 2026-12-02 records a review that reproduced a
  cross-transport shutdown deadlock and a deadline stall on a full stdin pipe (details in
  `docs/reports/repo-quality-2026-12-02.md`, not read by me). Read it before relying on deadlines.
- **Illegal move:** `GomocupEngine::deliver` produces `ErrorEvent{"engine returned an illegal move:
  ..."}` for off-board or occupied cells. It does not check blocked (WALL) cells: known gap in the
  handoff. It does not check rule violations.

## 6. Trust and testing: **partly supported**

- **Validating untrusted output:** `Position::play` checks `OutOfBounds`, `Blocked`, `Occupied`; use
  it on the engine's move in your own code (all three, including `Blocked`). The core has no win,
  forbidden-move or Caro logic and is not meant to; your server remains the rule authority. Parsers
  are total: they never throw and unknown lines become `UnparsedEvent`.
- **Scripted/fake engines:** the repo has `tests/fake_engine/fake_gomocup.cpp`,
  `tests/support/command_fakes.hpp` and real Rapfi transcripts in `tests/fixtures/`, but none are
  public. `Transport` is a small interface, so a fake transport is easy to write. A public test kit
  (scriptable fake, record/replay, trace decorator, conformance runner) is `features/dev-test-kit`
  (L, draft).

## 7. Adoption friction for JavaScript/Node: **needs a design decision**

- Public API is built from `std::expected`, `std::variant` (`SearchEvent`, `Value` with 8
  alternatives), `std::optional`, `std::function` (`RequestEncoder`, `LineParser`, `Until::done`)
  and `std::map<std::string, Value>`. None crosses a C boundary; a C API needs flat structs or JSON.
- No JSON serialisation in the library (gomo-cli has JSON Lines, in `apps/`).
- `EventSink` must outlive the terminal event; adapter destruction closes the transport and may
  emit an `ErrorEvent`; README requires "close the transport first". Hard to keep across a JS/C
  boundary without a handle-based API.
- Callbacks run on the "reader thread" and must not block; in a Worker that is the `sendCommand`
  call itself, so re-entrancy rules are needed.
- `Position` has no default constructor (`create` returns `expected`); a C API needs handles.
- No npm package or `.d.ts`; only CMake C++23 (GCC 15 verified). The library is unreleased and the
  namespace was just renamed from `pygomo` to `gomo`, so names may still move.

---

## Missing items and suggested order

| # | Item | Size | Belongs to | Why this position |
|---|---|---|---|---|
| 1 | Size spike: Emscripten build of core+parse+gomocup, measure `.wasm`, check `std::expected` | S | `language-bindings` | Cheapest; settles toolchain and size risk first |
| 2 | Check blocked (WALL) cells in the illegal-move check | S | bug (handoff: WALL gap) | Known bug; hits walls/Caro immediately |
| 3 | Single-thread model: host pushes lines into the adapter, no synchronous write under lock, timer instead of `std::thread` | L | `single-thread-event-model` | Prerequisite for anything in a Worker |
| 4 | Whole-block write on `Transport` | M | `single-thread-event-model` / `extensible-engine-commands` | Rapfi WASM exits on split blocks; depends on 3 |
| 5 | Capabilities (`canStop`, rectangular, multi-PV, analysis command) and quirk flags in the profile | L | `engine-capabilities-options` | App must know before searching that stop is impossible |
| 6 | PV count in the search request | M | `engine-capabilities-options` | Needed for analysis; today needs `sendRaw` |
| 7 | Typed option schema separate from `Rules::extensions`; per-purpose search presets | L | `engine-capabilities-options` | Needed for difficulty levels and per-purpose configs |
| 8 | Desynchronised state (`ERROR Unknown command` fatal) and engine restart | M | `adapter-state-machine` / `engine-lifecycle` (planning contents not read) | Single-thread stop means respawn; depends on 5 |
| 9 | Caro id 8, layout and YXBLOCK in the encoder; typed first-move zone | M | `extensible-engine-commands` / `engine-profile` | Not blocking: app can write a `RequestEncoder` meanwhile |
| 10 | Stable C API (flat handles, events as JSON or structs), Emscripten build, Worker transport | L | `language-bindings` | After 3, 4, 5 so the C ABI does not churn |
| 11 | Perspective: side to move in `InfoEvent` or a Black-view helper; verify Rapfi mate and winrate output | S-M | `detailed-search-analysis` or a new todo | Verify first (S), then design |
| 12 | Multi-PV snapshot aggregator per iteration | L | `library-use-case-layer` | Low priority; the app already has one |
| 13 | Public test kit (fake engine, record/replay, trace, conformance) | L | `dev-test-kit` | Useful to both sides; blocks nothing |

Every L item needs a planning, then an ADR, then todos of at most M
(`.claude/rules/task-size.md`). All six related plannings are drafts with empty Decision sections.

## Questions only the gomoku-vn owner can answer

1. Which Rapfi builds are the real targets: multi-thread only (needs cross-origin isolation) or
   single-thread too? This decides whether `canStop` is the main path or a fallback.
2. Should libgomo in the Worker only encode commands and parse output, or also own the engine
   lifecycle (restart, expiry)?
3. What is the maximum acceptable `.wasm` size for libgomo next to Rapfi?
4. What exactly is `YXBLOCK` used for (first-move zones, walls, both)? Is a list of coordinates
   enough or do you need a named region type?
5. At which layer must scores and win rates be Black-view: each `InfoEvent`, or only the final
   aggregated output?
6. Is a JSON-returning C API acceptable, or do you need a low-level struct ABI?
7. Do you depend on Rapfi V2 or only V3? V2 refuses RECTSTART and does not know Caro.
8. Which deadlines must be enforced on the client, and which does the server's lease cover? This
   decides whether `DeadlineEngine` must work in the Worker.
9. How long can you live with `Rules::extensions` holding both rules and engine settings, or do you
   need a typed option schema now?
