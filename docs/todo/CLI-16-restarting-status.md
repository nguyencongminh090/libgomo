---
id: CLI-16-restarting-status
type: todo
size: S
status: backlog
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

## Links
`docs/todo/CLI-07-tui-console-cmdline-status.md`
