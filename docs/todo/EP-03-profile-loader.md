---
id: EP-03-profile-loader
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Text loader for the extension syntax in the library

## Scope
`profile::load(file, text, Profile&)`: today's `command` and `parse` lines, errors with
file:line, unknown heads (`rule`, `layout`) returned to the caller. The quoting tokenizer moves
from `apps/gomo-cli/core/tokenizer` into the library; gomo-cli uses it from there.

## Don't
Change the syntax or an error message pinned by gomo-cli tests; move rule/layout handling.

## Traps
The built-in CLI name check is gomo-cli's: the loader cannot know product command words.

## Done-when
Features in `docs/features.json` with `"todo": "EP-03"`, written when the todo starts.

## Evidence
- 2026-11-30: all five `EP-03-*` features exit 0, rerun after the review fixes (suite: 334
  ctest entries incl. `build_release`, `dist01_install_consumer`, `style_doc_comments`; deps,
  cli-deps and format checks). Code: `include/gomo/profile/loader.hpp`, `include/gomo/profile/tokenizer.hpp`,
  `src/profile/loader.cpp`, `src/profile/tokenizer.cpp` (moved from gomo-cli, history kept);
  `apps/gomo-cli/core/tokenizer.hpp` is now aliases. Tests: `tests/profile/loader_test.cpp`,
  `tests/cli/ep03_oracle_test.cpp` (both loaders on the CLI-09 rows, same messages).
- Decisions not in the design (owner may review):
  - `LoadChecks{commandName, shapeName}`: caller hooks for product words. gomo-cli will pass its
    built-in names and `about` (EP-06); the hook runs at the old point (after the name syntax,
    before the duplicate and key=value checks), so the message a multi-fault line gets is
    unchanged. Name syntax and duplicates across calls stay in the library.
  - Every head other than `command`/`parse`, a quoted head included, is an `UnknownLine`
    (source + tokens after comment removal), never a load error; the caller words
    "unknown definition ..." itself.
  - The loader runs `checkCommandDef`/`checkShapeDef` last. Intended difference: a parse rule
    naming a field twice is now rejected (`r: field 'x' declared twice`); gomo-cli loads it.
    Pinned as an explicit oracle row. The sample `rapfi.ext` has no such rule.
  - The library error type is `profile::ColumnError`; gomo-cli keeps `ParseError` as its alias.
  - The regex is compiled at load only to reject it with its line; the model keeps text only.
  - `profile::fieldValue(ArgType, text)` sits beside gomo-cli's `fieldValue(ExtType)`; the
    duplicate goes with EP-06.
- Reviewer (2026-11-30): approve. Its two optional gaps were closed: a test pins the hook
  before the duplicate check, and the `load` doc says a line that does not tokenize is an error
  whatever its head (test added).

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
