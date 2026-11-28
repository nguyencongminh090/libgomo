---
id: CLI-14-custom-events-analysis-panel
type: todo
size: S
status: backlog
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli]
planning: gomo-cli
---
# Show parse-rule CustomEvents in the analysis panel

## Scope
Planning F8 says a parse rule's CustomEvent is shown in the analysis panel's custom area as well
as the console. CLI-09 built only the console side (custom colour, `7:custom` filter). Add the
latest CustomEvent per tag (tag and fields) to AnalysisView and render it under the table, with
snapshot tests. Found by the CLI-09 subagent; not built.

## Don't
No change to the extension file format or the parse-rule contract.

## Traps
The `about` tag is reserved for identify and the stop nudge; do not list it.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds a feature for it.

## Evidence

## Links
`docs/todo/CLI-09-extension-file.md`, `features/gomo-cli/planning.md`
