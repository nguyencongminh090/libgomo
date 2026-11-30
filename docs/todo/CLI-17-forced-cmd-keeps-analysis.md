---
id: CLI-17-forced-cmd-keeps-analysis
type: todo
size: S
status: done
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
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher. `cli17_keep`
failed before the fix (2 of 4 cases, 6 assertions: empty report, no PV) and passes after;
`CLI-17-tests` (`-R '^cli17_'`, `--no-tests=error`) 2/2 (`cli17_keep|reset`, 4 cases, 55
assertions); `CLI-17-dead-api` (`! grep -rn analysisCandidates apps tests`) passes; full suite
215/215; deps, format, line-length, doc-comment and ctest-coverage checks green. Fix-log entry
`CLI-17-01-forced-plain-cmd-wipes-analysis`. Owner approved (2026-11-28) removing
`analysisCandidates` and its one `CHECK` line in `cli05_encode`. Decisions: a pending command
resets the panel iff it would unforced, i.e. it is an Until (analysis, `cmd --until`, extension
Until); a forced `cmd --until` therefore resets. `requested_` and the reset share that condition,
so a kept report stays tied to the searched position. A pending `go` cannot occur (`go` is
refused unless Idle or NoAnswer), so the feature's "search" leg is covered by `cmd --until`.
`Pending::position` is reused as the flag instead of a new member.

## Links
`docs/archive/2026/CLI-08-analysis-panel-yxanalz.md`
