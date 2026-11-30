---
id: CLI-09-extension-file
type: todo
size: M
status: archived
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# Extension file: developer commands, parse rules and rule/layout keys

## Scope
Planning section 'Extension file (F8)': the line format and validation in core (table-driven doctest, malformed lines with file:line errors); wiring turns definitions into Command, a regex LineParser chained before parseGomocupLine, and encoder `INFO key value` lines for Rules/BoardLayout extensions. `ext rule|layout|clear` commands; user commands get completion. Sample `apps/gomo-cli/examples/rapfi.ext` run against Rapfi V2.

## Don't
No compiled or dynamic plugins.

## Traps
A parse rule may only produce non-terminal CustomEvents; reject a regex matching a move line like 7,7.

## Done-when
Features `CLI-09-*` in `docs/features.json` (`harness-track CLI-09`).

## Evidence
2026-11-28. Implemented by an Opus subagent; checks re-run by the dispatcher. New core
`extension_file` (format, validation, file:line errors), `ExtCall` action,
`ProtocolCommands::extension`, `Session::setExtensions`; wiring `checkGomocupParseRules`,
`extensionLineParser`; sample `apps/gomo-cli/examples/rapfi.ext`. ctest `cli09_*` 9/9 (18 cases)
default and tsan (`until-fail:3`, no report); full suite 208/208; checks green.

Manual (dispatcher, `script`, Rapfi V2 via `../../Lab/...`, `--ext apps/gomo-cli/examples/rapfi.ext`):
`:h`+Tab listed `hashclear  hashusage`; `:showinfo` sent `>> YXSHOWINFO` and got
`<< MESSAGE INFO MAX_THREAD_NUM 256`; `:hashusage` sent `>> YXSHOWHASHUSAGE` and got
`<< MESSAGE Transposition table full: 0.0%`; exit 0, no Rapfi left. The subagent also ran
nbest, vcthread, forbid, hashclear, a malformed file (file:line errors on the status line and
stderr) and `showinfo` before `go` filling the analysis panel (owner's YXSHOWINFO decision).

Decisions the planning did not settle: new key `setup=position` (START + YXBOARD before the
head, needed by Rapfi's position commands); `until=terminal` is an Until on `isTerminal`; any
terminal event ends an extension command; `force=yes` always forces; `regex_search` (users
anchor); the `about` tag is reserved; load errors skip the bad line; the file's rule/layout
entries apply to the Game at startup; sample rule `caution_factor=1` (Rapfi's default). Not
built: CustomEvents in the analysis panel's custom area (planning F8), recorded as CLI-14.

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
