---
id: CLI-13-status-text-escaping
type: todo
size: S
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
planning: 
---
# Escape engine text shown outside the console

## Scope
The console escapes control characters (CLI-07), but engine text also reaches the status bar
unescaped: the ABOUT name and version (`aboutName` in `apps/gomo-cli/core/session.cpp`), engine
error and `ERROR` message texts kept as `lastError()`, and notices. An engine line holding ESC
or a C1 control (U+0080-U+009F) could move the cursor or restyle the terminal. Found by an
automated security review of the CLI-07 commit. Fix: one shared escape function in core (the
console's `\xNN` rule, extended to C1), applied to every engine-sourced string before a
view-model holds it, and a length cap on the engine name. Regression tests with ESC and C1 in
an ABOUT reply and an ERROR line.

Risk is low: the engine is a program the user chose to run, which can already act as the user.
The fix is for consistency with the console and against a broken engine wrecking the screen.

## Don't
No change to the console's existing escaping or to what is sent to the engine.

## Traps
Escape at the view-model boundary, not in FTXUI rendering, so snapshot tests can check it.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds a feature for it.

## Evidence

## Links
`docs/todo/CLI-07-tui-console-cmdline-status.md`
