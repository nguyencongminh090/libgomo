---
id: CLI-05-fake-engine-session
type: todo
size: M
status: archived
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Fake Gomocup engine and the session integration test

## Scope
`tests/fake_engine/fake_gomocup.cpp`: a scripted Gomocup engine (START/RECTSTART/BOARD/BEGIN/TURN/YXSTOP/YXANALZ/ABOUT, canned INFO/MESSAGE/move lines, modes for ERROR reply, silence, exit with a code), replaying `tests/fixtures/gomocup/*.txt` where useful. The Session state machine (core) and EngineStack (wiring: ProcessTransport -> RawLogTransport -> GomocupEngine -> DeadlineEngine, layout encoder, ABOUT/YXANALZ commands, restart with generations). Integration test drives Session against the fake engine: search, stop, force-execute over a search, ERROR reply, timeout -> NoAnswer, engine death with exit status, restart. One case uses blocking `search()` on the stack.

## Don't
No TUI. Do not edit tests/fixtures files.

## Traps
Never call blocking search() on a thread that delivers events. Sinks live until the stack is destroyed. Close the transport before destroying DeadlineEngine.

## Done-when
Features `CLI-05-*` in `docs/features.json` (`harness-track CLI-05`).

## Evidence
2026-11-28. Implemented by an Opus subagent; checks re-run and the boundary code read by the
dispatcher. New `tests/fake_engine/fake_gomocup.cpp` (replay, think, silent, search-error,
analyze-error, die-on-search modes), core `protocol` (ProtocolCommands, RequestSink, EngineLink,
EngineFactory) and `session` (Session, nested SessionState), wiring `gomocup_protocol` and
`engine_stack`. 13 ctest entries `cli05_*` (22 cases): 13/13 default, 13/13 tsan with
`--repeat until-fail:3`, no tsan report. Full default suite 156/156. Style, deps, coverage and
harness checks green. Tests use the fake engine by absolute path (CLI-12 still open).

Threads: the reader runs the raw-log records, parsing, Until predicates, `RequestSink::onEvent`
(push only) and a force-queued write; the watchdog writes YXSTOP and pushes the timeout error;
the UI thread owns Session and every port call. Sinks live in the stack until it is destroyed.
`~EngineStack` closes the transport first. Restart: reset link, `nextGeneration()`, factory.

Interface decisions the planning did not settle (owner to confirm): `EngineEvent::last` added to
the CLI-04 queue item (marks the event that ended an Until request); new core interfaces
`EngineLink`, `RequestSink`, `EngineFactory`; `ProtocolCommands::analyze` takes a SearchRequest
plus candidates and adds nudge/error helpers; NoAnswer detected by DeadlineEngine's error text.
Other choices: after cancel an Until ends only on a terminal event or the ABOUT reply; `rule`
without a Gomocup id is refused at `go`, not inline; analyze candidates are all empty cells
(CLI-08 must refine); the YXANALZ predicate ends on any ERROR line, including V2's per-entry
"ignored" errors; walls go out as `INFO WALL` and `x,y,3` in BOARD; save/load/quit return
`Handled::Shell` for the TUI's file I/O.

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
