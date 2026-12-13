---
id: handoff
type: handoff
size: S
status: active
owner: claude
created: 2026-11-30
supersedes: []
links: [LIVE-04-engine-destructor-closes-transport, AUD-13-engine-destructor-closes-transport, EP-07-frames-doc-standard-tags, EP-09-gomocup-profile-frames, EP-10-cli-frames-tags-docs, ADR-05-engine-profile, EP-08-engine-profile-design]
---
# Handoff
Overwritten each session. Where the work stands between agent sessions.

## Doing now

2026-12-14 WKR-16 done. Line, loop and block steps support `unless=` (AUD-22).
Both acceptance checks passed. The Rapfi V3 profile remains unchanged per scope, so its
non-empty board multi-PV caveat below still applies.

2026-12-13 WKR-15 done. `SearchRequest::multiPv`, `multi_pv` condition and placeholder, `capabilities max_multi_pv=8` and `request when=multi_pv line="YXNBEST {multi_pv}"` in `rapfi-v3.ext`; cap and unhandled-count refusals return `Unsupported`. 390/390 ctest. Caveat: with a non-empty board `BOARD` already searches, so live V3 needs `YXBOARD` + skipped `BEGIN` via `unless=multi_pv` (WKR-16, TODO in the profile). No engine setter feeds `multiPv` yet.
2026-12-03 WKR-14 done. Added the Emscripten `wasm` CMake preset (`CMakePresets.json`,
`cmake/emscripten-toolchain.cmake`, `GOMO_BUILD_WASM` / `gomo_wasm` in `CMakeLists.txt`,
`src/wasm/gomo_wasm.cpp`) producing `build/wasm/gomo.wasm` (549,617 B / 536.7 KiB raw, 234.8 KiB
gzip -9) and `build/wasm/gomo.js` (15,782 B / 15.4 KiB raw, 5.2 KiB gzip -9) at `-Oz -flto`
(`docs/notes/2026-12-03-wasm-size.md`), plus the JS `WorkerTransport`
(`bindings/wasm/worker_transport.mjs`: `'\n'` unit grouping, buffered output pump during
synchronous `sendCommand`, deadline `tick()`, single-thread `terminate()`). Verified all four
gomoku-vn Rapfi V3 golden fixtures (79 detail blocks + 79 summary info events, `blackView` sign
flip, `mateIn`, `BOARD`/`YXBLOCK` unit grouping, push `gomo_set_sink` callback) in Node via
`tests/wasm/replay_fixtures.mjs`, `scripts/check-thread-free-deps.sh`, and the full `WKR-14-suite`
(389/389 CTest including Release build and installed-package consumer, 7 optional live skipped,
plus core-deps, format, doc-comments, line-length and harness checks). See `AUD-21`.

2026-12-03 WKR-13 done. Added the handle-based JSON C API target `gomo_c` (`gomo::c`) with pure
ISO C11 header `include/gomo/c/gomo.h` and `src/c/gomo_c.cpp` (`gomo_schema_version`,
`gomo_create`, `gomo_last_error`, `gomo_destroy`, `gomo_set_writer`, `gomo_poll_command`,
`gomo_set_sink`, `gomo_poll`, `gomo_set_rules`, `gomo_set_options`, `gomo_start_search`,
`gomo_feed_line`, `gomo_feed_closed`, `gomo_tick`, `gomo_stop`, `gomo_send_raw`,
`gomo_capabilities`, `gomo_state`, `gomo_engine_info`, `gomo_free`), backed by a single-thread
unit-preserving `UnitPumpTransport` and `ManualScheduler` under `DeadlineEngine`. Verified with C11
header compile check, `wkr13_drive` and `wkr13_bad_input` (default and tsan, including driving
`fake_gomocup` through the C API), `scripts/check-thread-free-deps.sh`, and the full `WKR-13-suite`
(389/389 CTest including Release build and installed-package consumer, 7 optional live skipped, plus
core-deps, format, doc-comments, line-length and harness checks). See `AUD-20`.

2026-12-03 WKR-12 done. Added the pure, thread-free, exception-free `gomo_json` (`gomo::json`)
target linking `gomo::core` (`include/gomo/json/{error,writer,reader,schema,json}.hpp` and
`src/json/{writer,reader,schema}.cpp`): hand-written RFC 8259 writer and recursive-descent reader
with nesting cap, UTF-16 surrogate pair handling, and versioned v1 schema codecs (`schemaVersion: 1`)
for all 9 `SearchEvent` kinds (with derived `blackView` score/winrate helpers on `InfoEvent` and
`Candidate`), `Rules`, `Position`/`BoardLayout`, `Limits`, `Capabilities`, `EngineInfo`,
`ApiResult`, and `Options`. Verified with `wkr12_codec`, `wkr12_events`, `wkr12_types` (default and
tsan), `scripts/check-thread-free-deps.sh`, Emscripten 6.0.10 `-Oz -flto` `.wasm` size measurement
(`docs/notes/2026-12-03-json-size.md`: `adapter_plus_json` 371.6 KB raw / 172.4 KB gzip, full
profile-driven Worker surface 486.7 KB raw / 216.7 KB gzip, `gomo_json` delta +35.8 KB on Worker
surface / +60.7 KB all codecs, `-fno-exceptions -Werror` clean), and the full `WKR-12-suite`
(387/387 CTest including Release build and installed-package consumer, 7 optional live skipped, plus
core-deps, format, doc-comments, line-length and harness checks). See `AUD-19`.

2026-12-03 WKR-11 done. Added `SearchRequest::rootExclusions` and `kRootExclusionsOption`, the
declarative `RequestTemplate` model (`RuleMapping`, `LineStep`, `ForEachStep`, `LimitsStep`,
`BlockStep`, `encodeRequest`, `requestEncoder`) and `rule-map` / `request` profile loader heads
(preserving `rule` and `layout` as caller `UnknownLine`s), `gomocupProfileRequestEncoder` and
`gomocupProfileBlocks`, `GomocupEngine::setOption("rootExclusions", std::vector<Coord>)`, the
Rapfi V3 request script in `apps/gomo-cli/examples/rapfi-v3.ext` (Caro `variant=caro` ->
`INFO rule 8`, `RECTSTART`, `x,y,3` walls in every board block including empty walled boards,
`INFO TORUS 1`, `INFO YXPORTAL`, `YXBLOCKRESET` + conditional `YXBLOCK .. DONE`), and `gomo-cli`
wiring. Verified with `wkr11_loader`, `wkr11_script`, `wkr11_root_exclusions` (default and tsan),
`check-thread-free-deps.sh`, live Rapfi V3 via `gomo-cli --batch --json` (Caro+wall+portal+torus
and 15x10 rect Caro+wall), and the full `WKR-11-suite` (384/384 CTest including Release build and
installed-package consumer, 7 optional live skipped, plus core-deps, format, doc-comments,
line-length and harness checks). See `AUD-18`.

2026-12-03 WKR-10 done. Added `EngineState { Ready, Busy, Desynced, Closed }` with defaulted
`EnginePort::state()` (implemented on `GomocupEngine`, `GtpEngine`, `KataGomoEngine` and
`DeadlineEngine`), profile `fatal regex="<ECMAScript>"` loading/compilation (`fatalErrorMatcher`,
`gomocupProfileFatalErrors`), and Gomocup fatal desync handling wired into `GomocupEngine` and
`gomo-cli`. Explicit matching `ERROR` lines end the search with an `ErrorEvent`, enter `Desynced`,
and refuse later `startSearch`/`setOption`/`execute` with `NotReady` until the transport is
replaced; non-matching `ERROR` lines keep GOMO-04 behaviour. Verified with `wkr10_loader`,
`wkr10_desync`, `gomo-cli --json --script` against `fake_gomocup`, `check-thread-free-deps.sh`,
and the full `WKR-10-suite` (381/381 CTest including Release build and installed-package consumer,
7 optional live skipped, plus core-deps, format, doc-comments, line-length and harness checks).
See `AUD-17`.

2026-12-03 the owner selected ImageGen concept 09, Duplex Stones. The SVG
wordmarks and icons are in `docs/brand/libgomo-duplex-*.svg`. The light and
dark proofs and 16-pixel icon samples are in `docs/reports/libgomo-duplex-preview.png`.
The root README centers the matching wordmark for light and dark themes.

2026-12-02 drafted a libgomo logo. The standalone SVGs are in `docs/brand/`.
The browser-rendered preview is in `docs/reports/libgomo-logo-preview.png`.

2026-12-02 WKR-09 done. `setOption` validates typed profile settings and returns `Busy`
during a search. The Gomocup request encoder reads all four search-limit bindings from the
profile. Native and CLI searches against live Rapfi V3 passed. CTest passed 379/379, including
Release, the installed-package check and all live entries. Core dependency, format and harness
checks passed. `pvCount` is the standard setting name. Rapfi V3's `YXNBEST` starts a search,
so a V3 multi-PV request goes through the search command path. See AUD-16 for syntax and semantics.

2026-12-02 WKR-07 done. The shipped `rapfi-v3.ext` profile mapped 79 detail blocks from the
four gomoku-vn transcripts, one typed `InfoEvent` per block with no unparsed search output.
CLI replay and a live Rapfi V3 search passed. The full suite passed 377/377, including the
Release build, installed-package consumer and live tests. Core dependency, format and harness
checks passed. The Rapfi rate uses scale 1 and its perspective is unknown. A later `MESSAGE`
event can replace a candidate row's displayed win rate in the CLI.

2026-12-02 WKR-05 reverified on `8845cb8`. Commit `ada94b7` implements
`MateUnknown` and `MatedUnknown`. Smoke and the three `wkr05_*` tests passed.
The rebuilt CLI emitted both `+M*` and `-M*` in JSONL best-move records
against the replay engine. The default suite passed 368 tests, including the Release build
and installed-package consumer. Seven optional live tests skipped. The core dependency,
formatting, and harness checks passed.

2026-12-02 WKR-03 done. `GOMO_ENABLE_THREADS=OFF` builds the adapters with
`gomo::pump` and `gomo::deadline`. The dependency check and both installed-package searches
passed. The default suite passed with 368 tests and seven optional live skips, including
a successful Release build and style checks. The native search example returned a move
against Rapfi V2.

2026-12-02 WKR-01 done (uncommitted, in the shared worktree with WKR-02 edits): `Scheduler`/`ThreadScheduler`/`ManualScheduler`, `DeadlineEngine` on timers instead of threads. Full suite 375/375. `dead1_callback` flakes about 4% now (was 0.5%): test race, see the todo Evidence. Next: WKR-02 (already in progress in the tree), then WKR-03.

2026-12-02 WKR-02 written: `PumpTransport` and tests `wkr02_*` pass, features `WKR-02-pump`/`-order` true; `WKR-02-suite` waits for the WKR-01 session's uncommitted `deadline_engine` edits to land (then run the full suite and mark done). Files are uncommitted.

2026-12-02 WKR-06 done in `ada94b7`. Adapter events carry `sideToMove` and
`pvCount`. The profile declares the win-rate perspective for `blackView`.
Verification is recorded in the WKR-06 todo.

2026-12-02 WKR-08 done (uncommitted in shared worktree alongside WKR-04/WKR-05/WKR-06): fixed `SyncSink` race in `tests/profile/wkr08_capabilities_test.cpp` (waits for terminal event during search and snapshots under mutex; 20/20 default and 10/10 tsan pass). Full `WKR-08-suite` passed: 372/372 ctest (including `build_release`, `dist01_install_consumer`, 7 live skipped), `check-core-deps`, `check-format`, `check-doc-comments`, `check-line-length`, and `harness-check` (0 errors). All three features (`WKR-08-declare`, `WKR-08-info`, `WKR-08-suite`) are `passes: true` and WKR-08 is `done`. Left uncommitted because WKR-04/05/06 share uncommitted edits in the same worktree (WKR-05/WKR-06 can now rerun their full suite).

2026-12-02 TRANS-01 done: `ProcessTransport` join mutex is per instance, so an `onClosed` that closes another transport no longer deadlocks (test `trans01_close_callback`). Next: TRANS-02 (deadline stall on a full stdin pipe).

2026-12-02 TRANS-02 fix written, not committed as done: `DeadlineEngine` runs its deadline `stop()` on a stopper thread, test `trans02_full_pipe` (red without the fix, green with), fix-log entry. `TRANS-02-suite` is still false: another session had WKR-04/05 edits open in the tree (`gomocup_engine.cpp` did not compile), so the full suite could not be judged. Rerun the suite once they land, then mark the todo done.

2026-12-02 gomoku-vn asked what libgomo needs to run in a browser Web Worker. Feedback report:
`docs/reports/libgomo-feedback-gomoku-vn-2026-12-02.md` (sent to the gomoku-vn session with the
owner's answers received: V3 only, JSON C API, Black view on InfoEvent, timer-based deadline,
profile-driven options). Done: GOMO-08-01 (engine move onto a WALL cell, commit `ae99a79`) and
the WASM size spike (`docs/notes/2026-12-02-spike-wasm-size.md`: core+parse 86 KB, with the
Gomocup adapter 351 KB raw / 160 KB gzip at -Oz; C API and JSON not included).

2026-12-02 repository review at `517f387` reproduced a cross-transport shutdown
deadlock, a deadline stall on a full stdin pipe, and the known WALL move validation gap.
All seven live Rapfi CTest entries passed, and gomo-cli batch returned a JSONL best move.
Findings and verification are in [the review report](reports/repo-quality-2026-12-02.md).

2026-12-01 workspace cleanup removed generated CMake build trees, the temporary
install check, and the unpacked CLI package. The CLI archive was retained after
checking its contents against the unpacked copy. Smoke passed before cleanup.

2026-12-01 CORE-11 done after owner review. The guide and PDF clarify platform support,
blocking-search deadlines and the full suite's formatter requirement. All four approved
acceptance checks passed, including both CMake consumer paths in fresh builds.

2026-12-01 removed middle dot separators from the architecture page and Draw.io
diagram. Regenerated the PNG with embedded source.

2026-12-01 architecture diagram alignment corrected. The extension points caption fits
inside its Draw.io tab in the regenerated PNG with embedded source. Smoke passed.
The visual regression check is in fix-log entry CORE-05-01.

2026-12-01 design refresh complete. The architecture, engine profile and gomo-cli designs
describe the shipped profile integration, multi-protocol wiring and LIVE-04 teardown.
All five Mermaid diagrams rendered, the Draw.io PNG was regenerated with its embedded
source, and all 28 targeted Debug tests passed.

LIVE-04 (2026-12-01) done: `GomocupEngine`, `GtpEngine` and `KataGomoEngine` close their
transport in the destructor once open() succeeded (owner choice B+A, audit AUD-13), so the
LIVE-02 crash cannot happen in library code. Regression: ctest `live04_*` (default and tsan).
LIVE-03 and LIVE-02 before it.

## Next step
- WKR-17, WKR-18 (JSON + engine plumbing for multiPv), WKR-19.
- All WKR-01..WKR-14 worker todos are done. Next: owner review of `gomo.wasm` size (536.7 KiB raw / 234.8 KiB gzip -9 vs ~500 KiB raw reference) and gomoku-vn P3 integration spike before freezing the v1 C API / JSON schema.
- 2026-12-02 (gomoku-vn browser use): plannings approved, ADR-06..ADR-12 written, 16 backlog
  todos created: TRANS-01, TRANS-02 (review findings, first), then WKR-01..WKR-14 in dependency
  order (scheduler, pump, thread-free targets, writeLines, Score kinds, InfoEvent fields, typed
  frames, capabilities, options, desync, request template, JSON layer, C API, WASM preset).
  Their features are in `docs/features.json` (all `passes: false`, test-name prefixes like `wkr01_`);
  start with TRANS-01. The gomoku-vn session (`gomoku-vn-86`) waits for the JSON schema
  draft (WKR-12).
- 2026-12-02: no L work started; each needs a planning decision first (single-thread/timer
  event model, canStop capabilities, side to move on InfoEvent, JSON C API). Order in the report.
  Open: KataGomoEngine and GtpEngine lack the blocked-cell check (encoders refuse walls today).
  Open: find why the Gomocup adapter adds about 265 KB to the .wasm (profile with a size tool).
- 2026-12-01: EP-07/EP-09/EP-10 owner approved; engine-profile planning closed (a `## Closed`
  note; status stays `approved` for the gate). harness-archive moved 78 done todos to
  `docs/archive/2026/` (backtick paths to them rewritten).
- 2026-12-01: LIVE-03 features (LIVE-03-ours/audit/checks) owner approved.
- Owner: rebuild `Lab/.../dev/rapfi/build-release` if it should be a live target (not this repo).

## Uncertain
- AUD-12 observations (not built, owner questions): a setup command refused with `ERROR` (e.g.
  `RECTSTART`) reaches the caller only as DeadlineEngine's "engine did not answer" at about
  turnTime + 2 x grace (ERROR is a MessageEvent, GOMO-04); ext09_live waits 10 s, less than that
  11 s path, so it fails with a bare timeout instead of the ErrorEvent.
- EP-07/09/10 features were written by Claude at todo start; owner approved them 2026-12-01.
  Owner decisions taken at EP-07 start: `map` head for the standard tags, frame body lines as
  one `lines` string.
- EP-07 decisions: a map to the default (`map r custom:r`) is refused; a custom tag naming
  another rule or frame is refused, but a later `parse`/`frame` named like an earlier map's tag
  is not checked; `until=custom:<rule>` is not checked against a later map of that rule.
- EP-09: a frame still open when Until work ends on a line outside it keeps assembling and its
  event goes to the next sink (documented rule, not handled). `onClosed` replays before
  `closed_` is set (a queued command may report "could not be sent" instead of "closed").
- EP-10: the unknown-head hint now lists every head (fix-log EP-10-01, owner approved
  2026-11-30; ep06 goldens re-recorded). Untested: the Shell's analysisCurrent gate for board notes and frames after `engine restart` are untested.
- EP-06 intended differences (rows in `tests/cli/ep06_test.cpp`): a parse rule naming a field
  twice is rejected; `GomocupProtocol::extension` refuses args that do not fit the def, and a
  String argument with a control byte or DEL (Session then answers Unsupported). `ep06_batch`
  goldens (`tests/fixtures/ep06`) were recorded from the pre-EP-06 binary; re-record only on an
  intended change (`tests/cli/ep06_batch.sh ... --record`).
- EP-05 decisions for owner review (in its Evidence): setup lines moved into gomo_gomocup,
  `profileCommand` returns completion None and refuses (Unsupported) bad args, a String with a
  control character and a non-finite Double; `matchesToken` public. The five EP-05 features
  were written by Claude at todo start (as EP-03/EP-04).
- EP-04 decisions for owner review (in its Evidence): `userShapes` returns expected,
  `dropGomocupTerminalShapes(Profile&)` instead of a const `profileWarnings`, the `protect`
  hook, unmatched optional groups (empty text for Custom, left out for Info/Message). The five
  EP-04 features were written by Claude at todo start (as EP-03's).
- EP-03 decisions for owner review (in its Evidence): `LoadChecks` hook, quoted/unknown heads as
  unknown lines, a parse rule naming a field twice is now rejected (gomo-cli accepted it), the
  name `ColumnError`. The five EP-03 features were written by Claude at todo start.
- EP-02 decisions not in the planning are listed in its Evidence (`mate` target, one Candidate
  per match, Message one field to `text`, reserved `gomo.*`, Coords fields allowed in the
  model, `findShape`); the owner may review.
- EP-06 option (c) narrows ADR-05's "extension tests are the safety net" (now in effect: old tests run
  on the frozen copy). Whether that needs a superseding ADR is the owner's call.
- DIST-02: `fake_gomocup` now builds in any POSIX tree (not only with gomo-cli). The examples
  were not added to the developer guide (the PDF would need a rebuild); each file and
  `examples/README.md` point to the guide sections instead. No CI config exists in the repo.
- BUILD-01: the fixes dodge GCC heuristics; a new copy of `Command`, `SearchEvent` or
  `SearchRequest` inside a brace init may trip it again (`build_release` will say). The
  default ctest is slower on a cold tree (about 70 s after a core header change; RUN_SERIAL, so
  it never runs beside the timing tests); skip with `-LE release_build`.
  DeadlineEngine copies Command field by field through a structured binding: a new Command
  field is a compile error there, not a silent drop.
- GRAM run: owner-approved deviations are in each GRAM todo's Evidence (extra lex units, strict
  `parseRange`, `UnparsedEvent ==` compares `line` only, CR/LF as blanks, exact large counts,
  KataGomo not framed, `kTerminalSamples` kept, Setter as a factory). GtpEngine feeds its Framer
  under `mutex_` (library predicates only), against the Framer doc's advice. A Duration
  formatted in ms above INT_MAX does not parse back. The `INFO PV` frame wire format is unverified.
- Live V3 checks use `Rapfi_V3_PTR/dev/rapfi/gomoku-portal-ui-distribute/pbrain-rapfi`.
- CLI-08: Rapfi shows live depth/score/PV only after `YXSHOWINFO`. Owner decision 2026-11-28:
  gomo-cli never sends it; the sample `rapfi.ext` (CLI-09) offers it as a user command (it puts
  V3 into GUI mode, where unknown commands get no reply). The Analysis panel is reached with
  `a`, not Tab.
- CLI-02 decisions not in the planning (listed in its Evidence): Actions carry an unresolved
  `CoordSpec`; `Go::timeGiven`; `--rule` takes one quoted value in the `rule` grammar; `--grace`
  empty = DeadlineEngine default; new public module `core/tokenizer`.
- CLI-03 decisions not in the planning (listed in its Evidence): script order and load
  whitelist (undo/redo added), block/portal toggles, `new` keeps rules and layout. A layout given
  through the API with duplicate cells does not survive save/load (toggles drop the duplicate).
- CLI-04: refused writes (may contain `\n`) are still recorded; CLI-07 console must
  cope. The `style_doc_comments` ctest does not cover `apps/gomo-cli/wiring` (passes by hand).
- CLI-05 interface decisions approved by the owner (2026-11-28): `EngineEvent::last`,
  EngineLink, RequestSink, EngineFactory, the ProtocolCommands shape, NoAnswer by error text.
- CloseReason include in core: kept (dispatcher decision 2026-11-28, owner delegated): the
  header is declarations only and the deps script allows it; a copied enum would be duplication.
- CLI-08 analyze, owner decision 2026-11-28 (in the CLI-08 todo): `analyze <coord>...` analyzes
  exactly the given cells; bare `analyze` is a parse error. The YXANALZ predicate ends on a
  terminal event, `ERROR No valid analyze move`, V3's `Unknown command`, or cancel + nudge, not
  on per-entry "ignored" errors. Tests using a bare `analyze` (cli02, cli05) get updated.
- CLI-07: ABOUT is sent by `Session::identify()` after start/restart; an engine that answers
  ABOUT with `UNKNOWN` or never stays Busy until `engine restart` (ABOUT is standard Gomocup,
  so not fixed). Typing `quit` without `:` quits on `q` but FTXUI still runs the queued `u`
  before the loop ends (CLI-06 behaviour). The feature steps say `../Lab/...`; from the repo it
  is `../../Lab/...`.
- `rule` with no Gomocup id is refused at `go`, not inline (needs a `supports` on the protocol).
- CLI-12 done (library): ProcessTransport makes a relative program path with '/' absolute when
  a workingDirectory is set. Rapfi path from the repo is `../../Lab/Rapfi_V2/...`.
- `dead1_callback` timing flake: failed once in a full run on 2026-11-29 again (passed 30
  reruns); earlier once in a parallel run (26 reruns passed).
- gomo-cli: manual runs use Rapfi V2 by path (`../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi`),
  not on PATH. `gomo_cli_engine` is an INTERFACE target until CLI-04 gives it sources.
  Design id `CLI-11` is taken by `docs/design/gomo-cli.md`; the next new CLI todo is CLI-12.
- LIVE-01: YXANALZ asserts one of the two listed moves (spike saw only 9,9; 6,6 also appears).
  V3 stable and the AUD-08 drop race are not covered.
- TSAN-01: rechecked 2026-11-29 after BUILD-01: the tsan preset still needs both -Wno-error
  flags (2 test objects, gomocup_engine_test and session_test; see TSAN-01 Evidence). Owner
  kept them. No GCC bug id verified; recheck after a GCC upgrade.
- EXT-10: Rapfi V3 may drop a command written right after its move (AUD-08); built as planned,
  documented only (owner decision 2026-11-23). V2 YXANALZ with no valid move answers only ERROR,
  which is not terminal: Busy until close (use Until). GTP CommandPort supports None only.
- GomocupEngine now serializes writes (writeMutex_ before mutex_): stop(), sendRaw and execute
  wait while another thread writes a script.
- The illegal-move check does not reject a move on a blocked (WALL) cell; BoardLayout == is
  order-sensitive.
- DeadlineEngine (CORE-02): a progress callback that never returns also holds back the timeout
  error and the destructor; one that makes the wrapped engine deliver its terminal event on the
  same thread deadlocks (documented in the header, not guarded).
- `dead1_serialization` assumes the watchdog reaches the timeout within a 250 ms window; 72
  parallel tsan runs passed, but a very loaded machine could still flake it.
- Guide pre-existing source lines over 100 columns (about 18) were left alone (no restyle outside changed text).
- check-doc-comments.sh is a heuristic: it checks types, aliases, free functions and public methods, not data members or enumerators (those are reviewed by hand). Overrides need their own `///` line each; accepting one group comment for them in the script would loosen the rule, so it needs an owner decision.
- GtpEngine::stop() is a no-op by protocol: docs/audit/AUD-02 (KataGomo reads stdin on one thread; genmove cannot be interrupted). Limits persist in the engine between searches.
- GTP and KataGomo `gom` shapes (GtpEngine, KataGomoEngine) are read from source only; no such engine was ever run. VCN rules and `kata-set-rule` not mapped.
- Late `[Pondering]` lines and `coord_conversion_mode` != none are not covered by any Gomocup fixture.
- GomocupEngine drops lines outside a search (by design, no sink). An `ERROR` during a search is a MessageEvent (GOMO-04); a search with turnTime ends with ErrorEvent "engine did not answer" only when wrapped in DeadlineEngine (DEAD-01..03); unwrapped there is no timeout. `KataGomoEngine` still ends the search on `ERROR` (KATA-01 feature).
- GtpEngine reply attribution assumes one reply per non-empty, non-comment line (AUD-04 Cost). Untested: stale replies of a failed search with a raw command between them (traced by the reviewer, correct).
- GtpEngine: text outside a reply during a search -> `MessageEvent`; unparsable analyze lines -> `UnparsedEvent` (kept, not lost). KataGomo (Gom2026 @ checked 2026-11-20) never prints `info string`, so nothing more is planned.
- `GTP-04-deps` tsan check no longer hangs after PORT-02 (owner may confirm it can stay passing).
- ProcessTransport: the child no longer gets terminal Ctrl-C (own process group). Processes that call setsid in the group escape the kill.
- Harness gate: `canonicalRel` always lower-cases (fail closed), so case variants ask even on a case-sensitive FS. `features/*/planning.md` asks the owner. `scripts/harness` is a manual copy of the skill scripts; re-sync after skill changes.
- DeadlineEngine: an engine that never answers after a timeout stays Busy; the caller must close it (docs/audit/AUD-03). The Gomocup timeout path ran against a real Rapfi (frozen with SIGSTOP, DEAD-04); GTP and KataGomo only against fake transports.

## Blockers
None.
