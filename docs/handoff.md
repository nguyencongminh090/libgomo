---
id: handoff
type: handoff
size: S
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
---
# Handoff
Overwritten each session. Where the work stands between agent sessions.

## Doing now
No todo is active. This session ran `prompts/orchestrator.md` over GRAM-01..09 (the
`protocol-grammar` planning): 6 waves, all 9 todos done, 18 features passing, one reviewer pass
(no correctness bug; doc and Evidence fixes in commit 5532003). A tsan run after review found a
use-after-free in GRAM-02 (`SlotValue::name` dangled; fixed in 4dfe2cf, fix-log GRAM-02-01).
Final: `ctest --preset default` 318/318, `ctest --preset tsan` 318/318 with no warnings, live
Rapfi V2 tests 7/7, gomo-cli `--batch` with `examples/rapfi.ext` against Rapfi V2 played a move.
Rollback point is still tag `backup/pre-orchestrator`.

## Next step
- Owner: reword feature `GRAM-07-tests`; it still says KataGomo goes through the envelope frame,
  but the owner decided (2026-11-29) to keep KataGomo line-based.
- Record follow-up todos: gomo-cli `gomocupSetupLines` / `GomocupProtocol::extension` onto
  `formatSetter`; `gram08_terminal` tests a state the load path never reaches; Gomocup parse is
  3.2x slower (Debug, partly `guessTokens` on every fallback line) if a budget is ever set.
- Fold the run's fixes into `prompts/orchestrator.md`: add `ctest --preset tsan` to the per-wave
  verify (it caught what Debug missed); the orchestrator commits each executor
  worktree before merging; it creates Claude implementers' worktrees itself (not
  `isolation: worktree`); prompts go through a file; clang-format after each merge; the TODO.md
  active marker is `[~]`; `harness-track.mjs` only shows a todo, so `passes` is set in
  `docs/features.json` after running `checked_by`.
- Then BUILD-01, DIST-01, DIST-02 (owner adds their features first), or `engine-profile`.

## Uncertain
- GRAM run: owner-approved deviations are in each GRAM todo's Evidence (extra lex units, strict
  `parseRange`, `UnparsedEvent ==` compares `line` only, CR/LF as blanks, exact large counts,
  KataGomo not framed, `kTerminalSamples` kept, Setter as a factory). GtpEngine feeds its Framer
  under `mutex_` (library predicates only), against the Framer doc's advice. A Duration
  formatted in ms above INT_MAX does not parse back. The `INFO PV` frame wire format is unverified.
- Live V3 checks use `Rapfi_V3_PTR/dev/rapfi/gomoku-portal-ui-distribute/pbrain-rapfi`; the dev
  `build-release` binary fails `ext09_live` (no answer on 15x10), and the failed REQUIRE then
  aborts with "pure virtual method called" (test teardown order; not filed yet).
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
- TSAN-01: the same g++ 15 warnings also break any other -O2 build with
  GOMO_WARNINGS_AS_ERRORS=ON (e.g. a Release preset); only the tsan preset was changed.
  No GCC bug id was verified; recheck the two -Wno-error flags after a GCC upgrade.
- EXT-10: Rapfi V3 may drop a command written right after its move (AUD-08); built as planned,
  documented only (owner decision 2026-11-23). V2 YXANALZ with no valid move answers only ERROR,
  which is not terminal: Busy until close (use Until). GTP CommandPort supports None only.
- GomocupEngine now serializes writes (writeMutex_ before mutex_): stop(), sendRaw and execute
  wait while another thread writes a script.
- The illegal-move check does not reject a move on a blocked (WALL) cell; BoardLayout == is
  order-sensitive.
- The Mermaid class diagram in `docs/design/architecture.md` has not been render-checked.
- DeadlineEngine (CORE-02): a progress callback that never returns also holds back the timeout
  error and the destructor; one that makes the wrapped engine deliver its terminal event on the
  same thread deadlocks (documented in the header, not guarded).
- `dead1_serialization` assumes the watchdog reaches the timeout within a 250 ms window; 72
  parallel tsan runs passed, but a very loaded machine could still flake it.
- `docs/design/architecture.md` links `deadline_engine.cpp#L78-L107` and
  `gomocup_engine.cpp#L136-L152`; re-check them when those files change.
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
