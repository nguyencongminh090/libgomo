---
id: DIST-02-examples
type: todo
size: M
status: active
owner: claude
created: 2026-11-29
supersedes: []
links: []
planning: 
---
# Small runnable examples for library consumers

## Scope
An `examples/` folder, built when an option is on, with short programs: run one Gomocup search
against an engine binary, stop a search, add a custom parser rule with `chainParsers`, wrap an
engine in `DeadlineEngine`. Each builds in CI so it cannot rot.

## Don't
Duplicate the developer guide; link to it instead.

## Traps
Examples that need a real engine must not run in the default ctest; build only, or use the fake engine.

## Done-when
Features `DIST-02-build`, `-run`, `-off` and `-suite` in `docs/features.json` (written by Claude
on the owner's "do DIST-02", like DIST-01; the owner may want to glance at them).

## Evidence

## Links
`docs/guide/developer-guide.tex`
