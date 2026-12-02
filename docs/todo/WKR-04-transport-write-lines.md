---
id: WKR-04-transport-write-lines
type: todo
size: M
status: backlog
owner: claude
created: 2026-12-02
supersedes: []
links: [transport-block-write, ADR-07-transport-write-lines]
planning: transport-block-write
---
# Transport::writeLines and profile-driven unit grouping

## Scope
Add `Transport::writeLines(span<const string_view>)` with a default loop over `writeLine`; the process transport overrides it to take its lock once; `PumpTransport` hands the joined unit to its write callback. The Gomocup adapter groups a flat script by the profile's block heads and terminator and writes each unit with one `writeLines`.

## Don't
Do not allow `\n` in `writeLine`. Do not change `RequestEncoder`.

## Traps
Units stay atomic against `stop()`. Old test fakes must compile unchanged.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

## Links
[ADR-07-transport-write-lines](../adr/ADR-07-transport-write-lines.md)
