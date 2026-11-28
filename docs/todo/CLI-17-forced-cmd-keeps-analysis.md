---
id: CLI-17-forced-cmd-keeps-analysis
type: todo
size: S
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
planning: 
---
# A forced plain command wipes the search's analysis

## Scope
When search A ends with a pending forced command B, `endRequest`
(`apps/gomo-cli/core/session.cpp:537-543`) calls `resetReports()` and moves `requested_` to B's
position. For a plain None `cmd --force`, nothing refills the panel, so A's report and best line
vanish (its best move survives through `searched_`). Keep A's report unless B is a search or an
analysis. Also remove the unused public `analysisCandidates` (`core/session.hpp:102-104`) once
its last test caller is reviewed. Found by the reviewer agent (CLI-10 review).

## Don't
No change to force or Until semantics.

## Traps
`session_test.cpp` still calls `analysisCandidates`; removing it edits a test, which needs the
owner.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds a feature for it.

## Evidence

## Links
`docs/todo/CLI-08-analysis-panel-yxanalz.md`
