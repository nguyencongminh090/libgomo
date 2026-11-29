---
id: BUILD-01-release-maybe-uninitialized
type: todo
size: M
status: backlog
owner: claude
created: 2026-11-29
supersedes: []
links: []
planning: 
---
# Release build fails with -Werror on GCC 15 maybe-uninitialized

## Scope
`cmake -DCMAKE_BUILD_TYPE=Release -DGOMO_WARNINGS_AS_ERRORS=ON` fails on g++ 15 with
`-Werror=maybe-uninitialized` in `src/katagomo/katagomo_engine.cpp:147` and
`src/gomocup/gomocup_engine.cpp`: the `std::function` inside `Command::Until`, held in the
`completion` variant of `Queued`, is reported as possibly uninitialized when `Queued{...}` is
built and moved. Debug builds pass. Find whether this is a GCC -O3 false positive or a real
lifetime issue, fix it at the source, and add a Release build with warnings as errors to CI
or a ctest entry so it cannot regress.

## Don't
Silence it globally (no project-wide `-Wno-maybe-uninitialized`).

## Traps
Only shows at -O2/-O3 after inlining; the Debug preset never sees it.

## Done-when
Features in `docs/features.json` with `"todo": "BUILD-01"` are the owner's to add.

## Evidence

## Links
`include/gomo/core/command_port.hpp`, `src/katagomo/katagomo_engine.cpp`,
`src/gomocup/gomocup_engine.cpp`
