---
id: CLI-15-refused-force-keeps-cancel
type: todo
size: S
status: done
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
2026-11-28. Implemented by an Opus subagent; checks re-run by the dispatcher. `cli15_refused`
failed before the fix (session still Busy after 3 s) and passes after (1 case, 17 assertions).
`CLI-15-tests` (`-R '^cli15_'`, `--no-tests=error`) 1/1; `CLI-15-tsan` 1/1 with no report; full
suite 209/209; tsan `^cli` 90/90; deps, format, line-length, doc-comment and ctest-coverage
checks green. Fix-log entry `CLI-15-01-refused-force-cancels-until`. Decisions: cancel after a
successful `execute` rather than undo on failure (no window where the reader thread sees a
false cancel); the refusal is produced by a test-only `RefusingLink` around the fake-engine
stack, since the real window (force claimed, not yet flushed) cannot be hit on purpose; the
test `Rig` gained a constructor taking an `EngineFactory` (the old one delegates to it).

## Links
`docs/archive/2026/CLI-05-fake-engine-session.md`
