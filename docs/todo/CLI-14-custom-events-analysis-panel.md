---
id: CLI-14-custom-events-analysis-panel
type: todo
size: S
status: done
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
2026-11-28. Implemented by a Sonnet subagent; checks re-run by the dispatcher. `CLI-14-tests`
(`-R '^cli14_'`, `--no-tests=error`) 3/3 (`cli14_session|view|panel`, 7 cases, 87 assertions);
full suite 224/224; deps, format, line-length, doc-comment and ctest-coverage checks green;
existing `cli08_panel` snapshots unchanged. The subagent's mutation check: dropping the `about`
filter fails `cli14_session`.
Decisions: Session keeps `customs_` (latest CustomEvent per tag, first-seen order) beside
`analysis_`, only for the active request, and clears it in `resetReports()` (so it follows the
panel: new request, pending Until, restart; kept by a forced plain cmd and by `identify()`);
CustomEvents of a plain None `cmd` are therefore not listed (no active request); `about` is
skipped when storing; rows are shown even for another position, like the table; a row reads
`tag  key=value ...` (coords in letter form, other values via `gomo::format`, bool as 1/0),
escaped with `escapeControls`; the panel shows at most `kMaxCustomRows` = 4 rows plus
`+N more`; the custom area appears only when there are rows and takes height from the table.

## Links
`docs/archive/2026/CLI-09-extension-file.md`, `features/gomo-cli/planning.md`
