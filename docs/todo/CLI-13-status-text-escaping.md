---
id: CLI-13-status-text-escaping
type: todo
size: S
status: done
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
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher. `CLI-13-tests`
(`-R '^cli13_'`, `--no-tests=error`) 4/4 (`cli13_escape|cap|about|error`, 12 cases, 47
assertions); full suite 213/213; deps, format, line-length, doc-comment and ctest-coverage
checks green. Manual: against Rapfi V2 the status bar still shows `engine Rapfi 0.44.01`.
New `core/text_escape` (`escapeControls`) replaces the console's file-local `escaped()`; Session
escapes ErrorEvent and ERROR-reply texts and the ABOUT name where it stores them (events stay
raw for reply and `--until` matching); `makeStatusView` also escapes the shell's message and
notice. Fake engine gained `--about-name` and `--error-text`. Decisions: a UTF-8 C1 is shown
byte by byte (`\xC2\x9B`); every byte that is not valid UTF-8 is escaped as `\xNN`, also in the
console (Latin-1 or GBK engine text now shows as escapes instead of mojibake: a widening of the
console rule beyond C1, for the owner to confirm); `kEngineNameMaxChars` = 64 code points
(an escape counts as its characters), a cut name ends with `…`; escaping is idempotent.

## Links
`docs/archive/2026/CLI-07-tui-console-cmdline-status.md`
