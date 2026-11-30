---
id: CLI-12-engine-path-before-chdir
type: todo
size: M
status: done
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
planning: 
---
# Resolve a relative engine path before the engine's working directory changes

## Scope
`ProcessTransport` adds the `chdir` file action before `posix_spawnp`
(`src/process/process_transport.cpp:89-104`), so a relative program path containing `/` is
looked up from the new working directory. With the default `--cwd` (the engine's own directory),
`gomo-cli --engine ../../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` fails with IoError. Found
by the CLI-02 subagent.

Owner decision 2026-11-28: fix it in the library when the fix is general. It is: a program path
is written from the caller's point of view, and `workingDirectory` describes the child's
environment, not where to find the program. `ProcessTransport::start` makes a relative program
path that contains `/` absolute against the caller's current directory before the spawn; a bare
name keeps the PATH lookup. Document it on `ProcessOptions::program`.

## Don't
Do not change `cli_args` in the core (it does no I/O). No other ProcessTransport behaviour.

## Traps
A bare name found through PATH must keep working; only paths with `/` change. The doctest
TEST_CASE names start with `cli12_` and need a ctest entry named `cli12_*`.

## Done-when
Feature `CLI-12-relative-program` in `docs/features.json` (`harness-track CLI-12`).

## Evidence
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher.
`cli12_relative_program` failed before the fix (spawn IoError) and passes after; ctest
`cli12_relative_program|bare_name|absolute_program` 3/3 with `--no-tests=error`. Full suite
159/159; style, deps and coverage checks green. Fix-log entry
`CLI-12-01-relative-program-after-chdir`. Decisions: argv[0] becomes the absolute path too (an
engine that finds files next to argv[0] still works from the new cwd); the rewrite applies only
when `workingDirectory` is set; no `lexically_normal` (wrong across symlinks).

## Links
`features/gomo-cli/planning.md`, `docs/archive/2026/CLI-02-command-parser.md`
