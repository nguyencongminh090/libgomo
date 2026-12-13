# Fix-log

Append-only. One entry per wrong-layer bug; see `templates/fix-log.md`.

## GTP-04-01-gtp4-test-not-registered (2026-11-20, owner: claude)

### Symptom
GTP-04 features were marked passing with `ctest --preset default -R gtp`, but that command never ran the new
`gtp4_message` test case. Found while drafting GTP-05 features (`ctest -N` listed no `gtp4` entry).

### First fix
None. GTP-04 relied on `ctest -R gtp` as its `checked_by`, assuming every test case in `pygomo_gtp_tests` is
run by ctest.

### Real source
`tests/CMakeLists.txt` registers each doctest group by name filter (`-tc=gtp2_<group>*`, `-tc=gtp3_<group>*`).
A new prefix (`gtp4_`) needs its own `add_test`; without it the case is built and silently never run.

### Corrected fix
`add_test(NAME gtp4_message COMMAND pygomo_gtp_tests "-tc=gtp4_message*")` (commit d1c2377).
`ctest -R gtp` now runs 12 entries, `gtp4_message` among them, and passes.

### Check that would have caught it
Compare each test binary's `-ltc` list against the registered `-tc=` filters and fail on any case no filter
matches (done by hand on 2026-11-20: only `gtp4_message` was missing). Not yet a script; candidate for a todo.
Also: when a todo adds a test case, its evidence should show the case name in `ctest` output.

## PORT-02-01-blocking-test-sink-use-after-free (2026-11-20, owner: claude)

### Symptom
`port_blocking` hung (22+ min) under the tsan preset on 2026-11-20; passed alone. Reproduced on the first
tsan run as a TSan SEGV in the worker thread at `tests/engine/blocking_search_test.cpp:27`.

### First fix
None. Suspected from reading (overlapping ctest runs were a distraction).

### Real source
The threaded `ScriptedEngine` worker sent an `InfoEvent` after the `BestMoveEvent`. `search()` returns as soon
as the terminal event is seen and destroys its stack `CollectingSink`; the worker then called into a freed
sink (use-after-free). Test bug, not a `blocking_search.cpp` bug; the `EventSink` contract is unchanged.

### Corrected fix
The after-terminal event is sent in the sync variant only (the sink is still alive there), and the
assertions (`info.size() == 2`) still prove it is ignored. The threaded variant cannot keep the internal sink alive.

### Check that would have caught it
`ctest --preset tsan -R port_blocking --repeat until-fail:50 --timeout 60` (feature PORT-02-no-hang).

## GTP-05-01-free-text-mistaken-for-header (2026-11-20, owner: claude)

### Symptom
Free text such as `=== Loaded ===` or `??x` during a search opened a reply in `GtpEngine::onLine`; at the next
blank line the search ended with `ErrorEvent{"engine reply carries no id"}` instead of delivering a MessageEvent.

### First fix
None.

### Real source
`parse::parseGtpResponseHeader` accepted any line starting with `=` or `?`. GTP requires marker, optional id
digits, then a space or the end of the line. The engine layer was right to trust the parser.

### Corrected fix
The parser returns nullopt when the char after the optional id is not blank (`src/parse/gtp_parser.cpp`).
`=`, `= text`, `=7`, `=7 K10`, `?`, `? msg` parse as before.

### Check that would have caught it
`gtp_header: a marker glued to other text is not a header` and `gtp5_text` (registered in `tests/CMakeLists.txt`).

## GTP-06-01-raw-reply-ends-search (2026-11-22, owner: claude)

### Symptom
After `GtpEngine::sendRaw("kata-set-param ...")`, the id-less `=` reply read during a search (or during a
search started right after) ended it with `ErrorEvent{"engine reply carries no id"}`. Found by reading the
code in DOC-02; reproduced by `gtp6_raw`.

### First fix
None shipped. A first attempt in the same session counted pending raw commands; review showed a raw
line written after the search's lines made a real id-less setup failure count as the raw reply.

### Real source
`GtpEngine::onReply` assumed every id-less reply belongs to the search. Raw commands are the other source
of id-less replies; `startSearch` also reset `inReply_`, cutting a raw reply that was being read.

### Corrected fix
A queue of unanswered commands in write order (search or raw), kept in step with the wire by `writeMutex_`;
`onReply` gives replies whose entry is raw to the caller as MessageEvent; `startSearch` keeps the reply
framing (`src/gtp/gtp_engine.cpp`, AUD-04).

### Check that would have caught it
`gtp6_raw` in `tests/gtp/gtp_engine_test.cpp` (registered in `tests/CMakeLists.txt`).

## CORE-02-01-overlapping-deadline-callbacks (2026-11-22, owner codex)

### Symptom

The watchdog could deliver `ErrorEvent` while the same sink was still handling `InfoEvent`.
The caller could then release the sink while the info callback was still using it.

### Real source

Both paths copied the borrowed sink pointer under the state mutex and released the mutex
before calling the sink. The terminal path had no record of callbacks already in progress.

### Corrected fix

`DeadlineEngine` claims the terminal event under the state mutex, stops accepting progress,
and waits for active callbacks to return. It releases the mutex before invoking the terminal
callback. The decorator returns `Busy` while delivery is pending or a late answer is owed.

### Regression check

`ctest --preset default -R '^dead1_serialization$'` holds an info callback open through expiry.
It checks callback order, exactly one terminal event, and late answers on both sides of
timeout delivery.

## CORE-04-01-failed-start-clears-newer-search (2026-11-22, owner claude)

### Symptom

`DeadlineEngine::startSearch` cleared `sink_` and `deadline_` whenever the wrapped engine
refused, without checking which search they belonged to. If the engine had already ended the
search through the relay and the sink had started a newer search from that terminal callback,
the newer search lost every event, its terminal event included, and had no deadline.

### Real source

The failure branch assumed the state it clears still belongs to its own call. Reproduced only
with a wrapped engine that ends the search and then refuses (the `EnginePort` contract says a
refused call never starts a search). The real adapters do this when the transport closes
between installing the sink and a failed write, but then a newer search cannot start (the
adapter stays NotReady or the write fails), judging by the adapter code (not run).

### Corrected fix

`startSearch` keeps the `searchId_` it took under the mutex and clears the state only while
that id is still current. A nested start that fails clears its own search, the outer call
leaves it alone.

### Regression check

`ctest --preset default -R '^core4_failed_start$'`: a contract-breaking `EnginePort` fake ends
the first search and refuses; the newer search still gets its BestMoveEvent or its timeout
ErrorEvent, and a nested start that is refused too leaves the decorator idle.

## PORT-03-01-closed-during-start-double-outcome (2026-11-22, owner claude)

### Symptom

`GomocupEngine`, `KataGomoEngine` and `GtpEngine` install the sink under the mutex, then write
the request outside it. When the transport closed between those steps, `onClosed` delivered
`ErrorEvent{"engine connection closed"}` and the failed write then returned `TransportFailed`:
two outcomes for one call, against "A refused call never starts a search" in `EnginePort`. GTP
also did this when a setup command was rejected with `?` before a later write failed.
Reproduced with fake transports for all four cases.

### First fix

CORE-04 (fix-log CORE-04-01) made `DeadlineEngine` tolerate the double outcome. That was the
caller's side; the adapters still broke the contract.

### Real source

The write-failure branch of each adapter's `startSearch` assumed the search was still its own
and live, so it always cleared `sink_` and reported failure, even after the sink had already
received the search's terminal event.

### Corrected fix

The branch now returns success when the search has already ended (`sink_` is null, or for
Gomocup and KataGomo a newer search holds it: `searchId_` differs). Only a still-live search is
cleared and refused. The `EnginePort` contract is unchanged (owner decision, PORT-03).

### Regression check

`ctest --preset default -R '^port3_'`: a fake transport closes (or GTP rejects setup) during
startSearch; the call succeeds and the sink gets exactly one ErrorEvent. A failed write while
the search is live is still refused with no event and leaves no sink.

## CLI-12-01-relative-program-after-chdir (2026-11-28, owner claude)

### Symptom

`gomo-cli --engine ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` failed with IoError: the
engine's working directory defaults to its own directory, and the relative path was then looked
up from there. Found by the CLI-02 subagent; reproduced by `cli12_relative_program`
(`./cli12_tree_<pid>/bin/where.sh` with a workingDirectory: `start()` returned IoError).

### First fix

None. The bug was noticed in the CLI, but the owner chose the library (2026-11-28): the CLI's
argument parser is in the core and does no I/O, and every `ProcessTransport` user has the bug.

### Real source

`ProcessTransport::start` adds `posix_spawn_file_actions_addchdir_np` before `posix_spawnp`, so
the child chdirs first and execs second; a program path with '/' was resolved against the new
directory instead of the caller's.

### Corrected fix

With a non-empty `workingDirectory`, a relative program path containing '/' is made absolute
(`std::filesystem::absolute`, caller's cwd) before the spawn and is used as argv[0] too, so an
engine that finds its files next to argv[0] still works. A bare name keeps the PATH lookup; an
absolute path and an empty `workingDirectory` are unchanged. Documented on
`ProcessOptions::program`.

### Regression check

`ctest --preset default -R '^cli12_'`: a relative script path with a workingDirectory starts,
prints an absolute argv[0] and runs in that directory; `sh` with a workingDirectory still goes
through PATH; an absolute path is used as given.

## CLI-15-01-refused-force-cancels-until (2026-11-28, owner claude)

### Symptom

A forced command refused by the library (EngineError::Busy, e.g. while another force is queued)
left the running Until cancelled with no nudge sent. A cancelled Until ends only on a terminal
event or the ABOUT nudge reply, so an analysis that would end on `ERROR No valid analyze move`
hung until a second `stop`. Found by the reviewer agent (CLI-10 review); reproduced by
`cli15_refused` (session stayed Busy for 3 s).

### First fix

None.

### Real source

`Session::run` (`apps/gomo-cli/core/session.cpp`) called `stuck->cancel()` before
`execute(..., {.force = true})` and returned early on a refusal, keeping the cancel.

### Corrected fix

Cancel the stuck Until, then nudge, only after `execute` accepted the force. Until the cancel
lands the reader thread still uses the Until's own predicate, which also ends on a terminal
event; a cancel on an Until that ended meanwhile is never read. Undoing the cancel on failure was
rejected: the set-then-clear window could make the reader thread drop the Until's own reply.
The real window: a force over a search is claimed but not yet flushed while the UI turns the
pending analysis into the running Until; a force typed then is refused.

### Regression check

`ctest --preset default -R '^cli15_'`: a test link refuses every forced `execute` with Busy; the
stuck Until still ends on its `ERROR` line with no YXSTOP or ABOUT sent. Also under tsan.

## CLI-17-01-forced-plain-cmd-wipes-analysis (2026-11-28, owner claude)

### Symptom

After `go`, a `cmd <X> --force` (no `--until`) over the search emptied the analysis panel when
the search ended: its report and best line vanished, only the best move stayed. Found by the
reviewer agent (CLI-10 review); reproduced by `cli17_keep` (report empty, no PV after Idle).

### First fix

None.

### Real source

`Session::run` stored the position in `Pending` for every forced command, and
`Session::endRequest` always moved `requested_` there and called `resetReports()` when the
pending command started. Unforced, a plain command touches neither; only an Until does.

### Corrected fix

`Pending::position` is set only for an Until (analysis, `cmd --until`, extension Until);
`endRequest` moves `requested_` and resets the reports only when it is set. A forced plain
command keeps the ended request's report and its position, so a move played meanwhile still
hides the stale line. The unused public `analysisCandidates` was removed with its one test line
(owner approval 2026-11-28).

### Regression check

`ctest --preset default -R '^cli17_'`: `cli17_keep` (report, PV and best move kept; tied to the
searched position) and `cli17_reset` (a forced analysis or `cmd --until` still starts empty).

## GRAM-02-01-slot-name-dangles-after-temporary-shape (2026-11-29, owner claude)

### Symptom

`ctest --preset tsan -R '^gram02_slots$'` failed: ThreadSanitizer heap-use-after-free at
`tests/core/line_shape_test.cpp:290` (`big->slots[0].name == "v"`) and `:308`
(`ShapeMatch::find`, `src/core/line_shape.cpp:118`). The freed block was the
`std::vector<Slot>` buffer of a `LineShape`, freed by `~LineShape` at `:287` and `:305`.
The Debug preset passed.

### First fix

None. The GRAM-02 wave was verified with the Debug preset only, where reading freed memory
usually still sees the old bytes, so the bug shipped as "passing".

### Real source

`SlotValue::name` was a `std::string_view` into the shape's `Slot::name` (as the GRAM-02 brief
specified). `matchShape` returns a `ShapeMatch` to the caller, so a match can outlive its shape:
`matchShape(nodesShape(), "n 15")` destroys the temporary shape at the end of the statement and
leaves every slot name dangling; `find`, `get` and `record` compare against freed memory. The
brief's lifetime ("views valid only during the mapper call") held for `ShapeSet::match` but not
for `matchShape`, added for framing and diagnostics. A lifetime contract was not an option: the
existing tests use temporary shapes and must not be changed.

Checked for the same pattern: `RecordField::key`/`text` view the matched text (lexemes and
substrings of the line), never the `RecordSpec`, so a Record is valid while the line is (tests
pass literals). GRAM-05 `shapeLine` owns its shape and keeps only `has_value()`; `frame.hpp` has
no view members. `gtp_parser.cpp` uses only `has_value()` within one expression. All safe.

### Corrected fix

`SlotValue::name` is now a `std::string` copied from `Slot::name`
(`include/gomo/core/line_shape.hpp`; no change in `src/`). Slot names are short, so the copy
stays in the string's inline buffer (no heap allocation), which keeps the brief's
allocation-light rule. The `ShapeMatch` doc now says slot names and tokens are owned, and only
`line` and Record views point into the line, valid while that line is.

### Regression check

`gram02_slots_lifetime` (runs under the existing `gram02_slots` ctest entry, `-tc=gram02_slots*`;
4 cases now): matches against temporary shapes with slot and Record names longer than the
inline buffer, then uses `slots[0].name`, `find`, `get` and `record` after the shape is gone.
Against the old header it gives 4 tsan heap-use-after-free reports; with the fix it is clean.
It only bites under a sanitizer, so the check is `ctest --preset tsan -R gram0` (66 tests), which
belongs in the per-wave verify next to the Debug preset for any todo returning views or matches.

## BUILD-01-01-release-o3-false-positives (2026-11-29, owner claude)

### Symptom
`cmake -DCMAKE_BUILD_TYPE=Release -DGOMO_WARNINGS_AS_ERRORS=ON` failed on g++ 15.2 in 11 objects:
maybe-uninitialized (std::function `_M_manager` in a `Command::Completion` copy, std::map root in a
`SearchRequest` temporary) and free-nonheap-object (`Value` variant copy-assign). Debug never saw it.

### First fix
TSAN-01 (2026-11) turned both warnings into non-errors in the tsan preset only; no Release build
was ever run, so the same failures stayed hidden.

### Real source
GCC false positives after -O2/-O3 inlining, on exception-cleanup paths of copies that throw
(std::function, std::map, std::vector). Proved with a std-only repro in the BUILD-01 todo
Evidence; no object lifetime in libgomo was wrong.

### Corrected fix
Reshaped each site so the copy that may throw is not inlined into an aggregate brace init: build a
local, copy-assign the completion, move it in (gomocup, katagomo, deadline engines); copy then
move (blocking_search); tests build SearchRequest through `tests/support/search_requests.hpp`
(moves only) and iterate Commands by pointer. Each site has a `BUILD-01` comment.

### Check that would have caught it
`release` preset and the `build_release` ctest entry (`scripts/check-release-build.sh`): the
default `ctest` run now builds Release -O3 with warnings as errors. Verified that reverting the
katagomo site makes `build_release` fail.

## EP-10-01-stale-unknown-head-hint (2026-11-30, owner claude)

### Symptom
gomo-cli answered an unknown extension head with `unknown definition '<head>' (command, parse,
rule, layout)`, though since EP-07 it also reads `frame`, `map` and `doc` lines.

### Real source
`loadExtensionFile` (`apps/gomo-cli/core/extension_file.cpp`) kept the pre-EP-07 hint text. EP-10
left it on purpose: the EP-06 goldens pinned it, and re-recording them was an owner call. Owner
approved the fix on 2026-11-30.

### Corrected fix
The hint now reads `(command, parse, frame, map, doc, rule, layout)`. `tests/fixtures/ep06/
expected.err` re-recorded (only the two unknown-head lines changed). `ep06_test` `same()` maps the
frozen legacy copy's old hint to the new one as an explicit intended difference; the legacy copy
and its own test (`cli09_malformed`) keep the old text.

### Check that would have caught it
`ep10_help intended difference: frame, map and doc lines now load in gomo-cli` now pins the full
hint, and `ep06_batch` pins it on the real binary's stderr.

## LIVE-02-01-live-test-listener-dies-first (2026-11-30, owner claude)

### Symptom
`ext09_live` against the dev Rapfi V3 `build-release` binary failed its `REQUIRE(sink.wait(10s))`
(no answer on 15x10), then aborted with "pure virtual method called" and doctest reported
`test case CRASHED: SIGABRT` instead of one failed assertion.

### First fix
None. The todo's first guess (the DeadlineEngine watchdog calling a destroyed `Terminal`) was
wrong: `~DeadlineEngine` joins the watchdog at about 10 s, before its second deadline (about 11 s).

### Real source
The tests, not the library. Every live case declared `ProcessTransport t` before `GomocupEngine
engine(t)` and closed `t` only at the end of the happy path. A thrown REQUIRE destroyed the engine
(the transport's listener) first; `~ProcessTransport` then called `close()`, and its reader thread
delivered `onClosed` to the dead engine: a pure virtual call. Any throwing REQUIRE before
`t.close()` aborted the same way, in `gomo2_*`, `ext09_live` and `runForce` (`ext10_live`);
`gomo7_live` was safe (its listener is declared before the transport). The library contracts
(`Transport::start`: the listener outlives the transport; `GomocupEngine`: the transport outlives
the engine) only hold together if the transport is closed before the engine dies.

### Corrected fix
`tests/support/close_on_unwind.hpp`: `test::CloseOnUnwind` closes the transport when its scope
is left by an exception. Each live case declares its sinks after the engine stack and the guard
after the sinks (before any lock on a sink), so the close reaches a live engine, relay and sink;
`runForce` has a second guard per round for that round's sinks. Assertions are unchanged.

### Check that would have caught it
`live02_abandon` (default suite and tsan, `fake_gomocup --silent`, no real Rapfi): ext09's layout
with a search that never answers, abandoned by a throw. Without the guard it aborts with SIGABRT
(seen red before the fix); with it it passes.

## CORE-05-01-extension-points-tab-overlaps-label (2026-12-01, owner: codex)

### Symptom
The right edge of the extension points tab crossed its caption in the architecture PNG.

### Real source
The Draw.io folder shape allocated 200 diagram units to the tab, which was too narrow
for its caption.

### Corrected fix
Widened the tab to 370 diagram units and regenerated the PNG with embedded source.

### Check that would have caught it
Export `docs/design/architecture.drawio` as a PNG at 125% with the diagram embedded.
At native image size, verify the entire extension points caption sits inside the tab
and its right edge clears the last character. The 2026-12-01 export clears it by 26 pixels.

## GOMO-08-01-gomocup-move-on-wall-cell (2026-12-02, owner claude)

### Symptom
On a board with `blocked={{7,7}}` and a custom encoder, a Rapfi reply `7,7` reached the sink
as `BestMoveEvent` although `Position::play({7,7})` refuses the cell (`Blocked`). Found by the
2026-12-02 repository review (`docs/reports/repo-quality-2026-12-02.md`).

### Real source
`GomocupEngine::deliver` checked only `contains` and `occupied`; the core's own `Blocked` rule
was not applied to the engine's reply. The first reproduction (fake transport, no real Rapfi)
already shows it, so the layer is the adapter, not the parser.

### Corrected fix
`src/gomocup/gomocup_engine.cpp`: the illegal-move check also tests `position_->blocked(coord)`.
Scope is the Gomocup adapter only. `KataGomoEngine` has the same two-term check
(`katagomo_engine.cpp:101`) and `GtpEngine` checks only `occupied`, but their default encoders
refuse a non-default layout, so a wall cannot reach them without a custom encoder; not changed
here, record as a todo if wanted.

### Check that would have caught it
`gomo_events: a move onto a blocked cell is an illegal move` in
`tests/gomocup/gomocup_engine_test.cpp` (covered by the existing `gomo_events*` ctest entry):
red before the fix (CHECK on the `ErrorEvent` failed), green after. Full default suite:
358 entries, 0 failed; `scripts/check-format.sh` OK.

## BUILD-02-01-release-search-request (2026-12-14, owner codex)

### Symptom
GCC 15.2 rejected `wkr18_fields` at `-O3 -Werror` in the inlined destructor of
`request.rules.extensions`.

### Real source
The test constructed the default Rules map before copying Position into the aggregate.
GCC warned on the cleanup path for that potentially throwing copy, as in BUILD-01.
The map has an explicit empty initializer and is already constructed when the copy starts.

### Corrected fix
Use the existing `gomo::test::makeRequest` helper. It takes Position by value and moves
it into the request. All assertions and compiler flags stay intact.

### Regression check
Run the default `build_release` guard and Release `wkr18_fields` (BUILD-02).
