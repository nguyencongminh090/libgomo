---
id: CLI-24-cli-flags-help-load-aliases
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2]
planning: gomo-cli-v2
---
# Short CLI flags, documented help, startup load, and command aliases

## Scope
- Support short startup flags (`-h`, `-v`, `-e`, `-b`, `-r`, `-t`, `-p`) alongside existing `--long`
  flags in `parseArgs()`.
- Expand `usage()` with option descriptions and default values (`15x15`, `5000ms`, `gomocup`).
- Add `--load <file>` to replay a saved command script into the initial game before entering the
  TUI (or batch runner).
- Add short command aliases (`p`, `n`, `q`, `a`, `u`, `r`) and `:help [command]` in
  `command_parser.cpp`.

## Don't
- Do not break existing `--long` flags or extension command name collision checks (aliases must not
  shadow or be shadowed unexpectedly).

## Traps
- Ensure `--arg -foo` still accepts values starting with `-` even after adding short-flag parsing.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-24`.

## Evidence
2026-11-29:
- Added short startup flags (`-h`, `-v`, `-e`, `-b`, `-r`, `-t`, `-p`) and `--load <file>` to
  `core/cli_args.{hpp,cpp}`, preserving `--arg -foo` verbatim handling and duplicate detection
  across short/long pairs. Updated `cli02_args` malformed-flag test from `-e` to `-z`.
- Expanded `usage()` with option descriptions and defaults (`15x15`, `5000ms`, `gomocup`).
- Wired `--load <file>` replay in `tui/main.cpp` before starting the engine.
- Added short command aliases (`p`, `n`, `q`, `a`, `u`, `r`) and `commandHelp()` in
  `core/command_parser.{hpp,cpp}`; canonical built-ins still reject extension clashes while loaded
  extension commands take precedence over short aliases (keeping `cli09_malformed` intact).
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli24_'`: 3/3 passed.
  - `ctest --preset default --output-on-failure`: 248/248 passed (7 live skipped).
  - All dep, format, line-length, doc-comment, ctest-coverage, and harness checks passed.

## Links
`features/gomo-cli-v2/planning.md`, `apps/gomo-cli/core/cli_args.cpp`
