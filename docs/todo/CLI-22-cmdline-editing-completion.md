---
id: CLI-22-cmdline-editing-completion
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2]
planning: gomo-cli-v2
---
# CommandLine cursor editing and multi-word Tab completion

## Scope
- Add a UTF-8-aware cursor index to `CommandLine` supporting `Left`, `Right`, `Home`, `End`,
  `Delete`, `Backspace` at cursor, `Ctrl-W` (delete previous word), and `Ctrl-U` (clear line).
- Render the inverted cursor at the actual cursor position in `renderCommandLine()`.
- Extend Tab completion past the first word for subcommands (`rule`, `layout`, `engine`, `ext`)
  and flags (`--force`, `--until`).

## Don't
- Do not change command grammar or add aliases (`CLI-24`).

## Traps
- Preserve UTF-8 code-point boundaries on every cursor move and erase operation.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-22`.

## Evidence
2026-11-29:
- Added UTF-8 code-point-aware cursor editing to `CommandLine` (`core/ui_state.{hpp,cpp}`):
  `cursor()`, `moveLeft()`, `moveRight()`, `moveHome()`, `moveEnd()`, `erase()` (Backspace at
  cursor), `eraseForward()` (Delete), `eraseWord()` (Ctrl-W), and `clearLine()` (Ctrl-U).
- Updated `renderCommandLine()` (`tui/panels.{hpp,cpp}`) to invert the UTF-8 code point at the
  actual cursor position, and wired all editing keys in `Shell::onCommandKey()`.
- Added `completeArgument()` (`core/command_parser.{hpp,cpp}`) and multi-word Tab completion in
  `CommandLine::complete()` for `rule`, `layout`, `engine`, `ext`, `play`, `cmd`, and extension
  command flags (`--force`, `--until`).
- Updated `cli07_route` to move the cursor back right after testing `ArrowLeft` in command mode.
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli22_'`: 3/3 passed.
  - `ctest --preset default --output-on-failure`: 242/242 passed (7 live skipped).
  - All dep, format, line-length, doc-comment, ctest-coverage, and harness checks passed.

## Links
`features/gomo-cli-v2/planning.md`, `apps/gomo-cli/core/ui_state.cpp`
