---
id: windows-process-transport
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# ProcessTransport on Windows

Size L: platform and toolchain change.

## Goal
Run engine processes on Windows. Most Gomocup engines ship as Windows executables, and
`gomo::process` is POSIX only today.

## Non-goals
Porting gomo-cli (FTXUI) to Windows in the same change.

## Constraints
Same Transport contract and close semantics as the POSIX version (process group kill, no orphans).

## Options
## Decision
## Open questions
- Win32 API directly, or a portable process library?
- How is the Windows build tested (CI runner, cross-compile)?
