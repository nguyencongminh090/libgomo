---
id: WKR-09-option-schema
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [engine-capabilities-options, ADR-08-engine-capabilities-and-options, AUD-16-profile-option-bindings]
planning: engine-capabilities-options
---
# OptionSchema and setOption from the profile

## Scope
Add the profile `option` head (name, type, range, default, setter template), `setOption(name, Value)` validated against it, `Busy` while a search runs, and the Limits-to-options table as profile data (`turnTime`, `matchTime`, `maxDepth`, `maxNodes`). PV count is a standard option.

## Don't
Do not add `multiPv` to `Limits`. Do not queue options silently.

## Traps
Depends on WKR-08. `defaultGomocupRequest` keeps working for profiles without the table.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence

- `wkr09_option` passed. It checks loader validation and reads the Gomocup wire through
  `PumpTransport`, including Busy through `DeadlineEngine`, invalid values, no queued write,
  and recovery after a refused transport write.
- `wkr09_limits` passed. All four fields produced byte-for-byte legacy Gomocup lines, including
  a 64-bit node count. A custom template reached the transport, invalid or unmapped limits
  returned `Unsupported` before writing, and an empty table kept the legacy encoder behavior.
- A native caller loaded `rapfi-v3.ext`, enabled detail with `setOption` and searched with all
  four mapped limits. Live Rapfi V3 returned `8,6` and six typed `InfoEvent`s.
- A `gomo-cli --batch --json` run against live Rapfi V3 used profile templates with uppercase
  keys. The wire contained all four uppercase `INFO` lines in order and the engine returned
  `i9` at depth 4.
- The full `WKR-09-suite` command passed. CTest passed 379/379, including the Release build,
  installed-package consumer, all seven live Rapfi entries and the style checks. The separate
  core dependency, format and harness checks passed.

## Links
[ADR-08-engine-capabilities-and-options](../adr/ADR-08-engine-capabilities-and-options.md)
[AUD-16-profile-option-bindings](../audit/AUD-16-profile-option-bindings.md)
