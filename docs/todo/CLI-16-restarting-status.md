---
id: CLI-16-restarting-status
type: todo
size: S
status: done
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
planning: gomo-cli
---
# Show "restarting" while the engine restarts

## Scope
The planning's Teardown (`features/gomo-cli/planning.md:191-194`) says the status bar shows
"restarting" during the blocking restart. It is not built: `Session::restart`
(`apps/gomo-cli/core/session.cpp:104-127`) blocks the UI thread (up to about 1 s for the old
child's grace) with no frame drawn first. Draw a "restarting" status before the blocking part
(e.g. post the restart as a task after a frame). Found by the reviewer agent (CLI-10 review).

## Don't
Do not move the restart off the UI thread (the stack is owned there).

## Traps
Close the transport before destroying DeadlineEngine; the generation rule must still hold.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds a feature for it.

## Evidence
2026-11-28. Implemented by an Opus subagent; checks re-run by the dispatcher. `CLI-16-tests`
(`-R '^cli16_'`, `--no-tests=error`) 6/6 (`cli16_mark|status|order|merge|quit|keys`, 9 cases,
160 assertions); `CLI-16-tsan` 6/6, no report; full suite 221/221; tsan `^cli` 102/102; deps,
format, line-length, doc-comment and ctest-coverage checks green. `CLI-16-manual`: against Rapfi
V2 via `script`, `:engine restart` drew `engine Rapfi 0.44.01: restarting |`, then
`engine: busy |`, then `engine Rapfi 0.44.01: idle |`; no engine left.
Mechanism: `dispatch(EngineRestart)` only marks the Session (`requestRestart`); `Shell::render`
posts one wake (an FTXUI Event) per mark from inside the frame, because FTXUI v7.0.3 `RunOnce`
runs every posted task before `Draw`; the next `onEvent` runs `Session::restart` (teardown
unchanged) and `identify()`. All on the UI thread.
Decisions: the deferral is opt-in via a new defaulted `wake` argument of `Shell` (without it,
and in `Session::handle(EngineRestart)`, restart stays synchronous, so cli05/cli07 tests keep
their behaviour); while marked, engine actions (incl. `stop`, `raw`) are refused with "engine
is restarting" (not stored as `lastError()`), board actions work; the bar shows `restarting`
with the old engine's name and is not drawn as down over an old Closed/NoAnswer; a second
restart merges into the first; `quit` before the frame cancels the mark; any event after the
frame runs the restart first; a failed deferred restart shows its error and skips `identify()`.

## Links
`docs/archive/2026/CLI-07-tui-console-cmdline-status.md`
