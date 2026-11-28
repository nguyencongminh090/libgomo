---
id: CLI-15-refused-force-keeps-cancel
type: todo
size: S
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
planning: 
---
# A refused force leaves the running Until cancelled

## Scope
In `Session::run` (`apps/gomo-cli/core/session.cpp:407-411`) `stuck->cancel()` runs before
`execute()`. When the library refuses the force (Busy, e.g. a force already queued,
`src/gomocup/gomocup_engine.cpp:167`), the running Until stays cancelled and no nudge is sent,
so it ends only on a terminal event or the ABOUT reply: an analysis that would end on
`ERROR No valid analyze move` hangs until a second `stop`. Cancel only after a successful
`execute`, or undo the cancel on failure. Regression test against the fake engine. Found by the
reviewer agent (CLI-10 review).

## Don't
No change to the library's force semantics.

## Traps
The cancel flag is read by the predicate on the reader thread: keep it an atomic.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds a feature for it.

## Evidence

## Links
`docs/todo/CLI-05-fake-engine-session.md`
