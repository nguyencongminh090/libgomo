---
id: CLI-12-engine-path-before-chdir
type: todo
size: S
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
planning: 
---
# Resolve a relative engine path before the engine's working directory changes

## Scope
`ProcessTransport` adds the `chdir` file action before `posix_spawnp`
(`src/process/process_transport.cpp:89-104`), so a relative `--engine` path containing `/` is
looked up from the new working directory. With the default `--cwd` (the engine's own directory),
`gomo-cli --engine ../Lab/Rapfi_V2/rapfi/Rapfi/build/pbrain-rapfi` fails with IoError. Decide the
layer (the gomo-cli wiring making `program` absolute, or the library) and fix it there, with a
regression test. Found by the CLI-02 subagent; not built.

## Don't
Do not change `cli_args` in the core (it does no I/O).

## Traps
A bare name found through PATH must keep working; only paths with `/` are affected.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds a feature for it.

## Evidence

## Links
`features/gomo-cli/planning.md`, `docs/todo/CLI-02-command-parser.md`
