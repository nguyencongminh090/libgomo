---
id: CLI-10-docs-review
type: todo
size: M
status: done
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Document gomo-cli and get a review

## Scope
README and `docs/design/architecture.md` describe the app, its targets and the CLI option; usage section; reviewer agent second opinion recorded.

## Don't
No behaviour changes; reviewer findings become new todos.

## Traps
Re-check architecture.md line links after edits.

## Done-when
Features `CLI-10-*` in `docs/features.json` (`harness-track CLI-10`).

## Evidence
2026-11-28. Docs written by a Sonnet subagent; reviewer agent second opinion; checks run by the
dispatcher. CLI-10-suite `checked_by` exactly as written: rc 0; default 208/208, tsan `^cli`
89/89, check-core-deps OK, check-cli-deps OK, check-format OK, harness-check 3 findings
(CORE-08/09/10 FEATURE-NONE), 0 errors. CLI-10-docs: `docs-ok`. Default suite re-run after the
review fixes: 208/208.

Changed: README (gomo-cli section: build, flags, keys, commands, coordinates, save/load,
`--ext`, YXSHOWINFO), `docs/design/architecture.md` (first consumer section, targets, deps,
engine stack, threads; line links `gomocup_engine.cpp#L136-L152` and
`deadline_engine.cpp#L78-L107` re-checked, unchanged), and `docs/design/gomo-cli.md` (outside
the listed scope: corrected the target diagram and table, added "Decisions after the planning").
The Mermaid diagrams were not render-checked (no headless browser here).

Reviewer (read-only, could not run commands): thread boundary sound, no defect found; scope and
evidence of CLI-02..09 and CLI-12 hold. Fixed here: README `--until` and `force=yes`
descriptions, the overstated tui/wiring claim in gomo-cli.md, the stale "open question" in
CLI-08 Evidence. New backlog todos: CLI-15 (a refused force leaves the Until cancelled), CLI-16
("restarting" status not built), CLI-17 (a forced plain command wipes the analysis; dead
`analysisCandidates`). Owner questions: CLI-12 also makes argv[0] absolute; `CLI-08-live` checks
only that the report exists; the manual feature steps say `../Lab/...` (from the repo it is
`../../Lab/...`).

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
