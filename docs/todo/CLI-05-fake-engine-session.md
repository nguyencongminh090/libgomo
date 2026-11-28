---
id: CLI-05-fake-engine-session
type: todo
size: M
status: backlog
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

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
