---
id: EP-10-cli-frames-tags-docs
type: todo
size: M
status: done
owner: claude
created: 2026-11-30
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design, EP-07-frames-doc-standard-tags, EP-09-gomocup-profile-frames]
planning: engine-profile
---
# gomo-cli: profile frames, doc text, standard tags, docs

## Scope
Split from EP-07 (2026-11-30). gomo-cli builds the Gomocup frames from `--ext` files (other
protocols: a load message, as the terminal-shape drop), shows a command's `doc` text in
`help <command>`, and renders `gomo.cell` (board), `gomo.status` and `gomo.progress`; README
and developer guide sections on the profile syntax.

## Don't
Change the EP-06 goldens; a standard tag is not shown twice (custom rows list other tags).

## Traps
`customs_` keeps the latest event per tag; `gomo.cell` needs one entry per cell and
`gomo.status` one per key. Labels and values are engine text: escape them (CLI-13).

Since EP-07, gomo-cli's loader already accepts `frame`, `map` and `doc` lines (they were "unknown
definition" before): `map` works through userShapes, `frame` loads but is not wired, `doc` is not
shown, and the unknown-head hint "(command, parse, rule, layout)" is stale. Declare the change as
an explicit intended-difference row (as ep06 does) without editing the pinned goldens.

## Done-when
Features in `docs/features.json` with `"todo": "EP-10"`, written when the todo starts.

## Evidence
- 2026-11-30, each feature's checked_by run as written after the review fixes, all exit 0:
  EP-10-frames, -tags: "100% tests passed, 0 tests failed out of 1"; EP-10-help: ep10_help and
  ep10_batch "... out of 1" each; EP-10-compat: "... out of 30" and the `git diff --quiet
  e9c1e25` on the EP-06 goldens, legacy copy and old extension tests; EP-10-docs: greps exit 0;
  EP-10-suite: "100% tests passed, 0 tests failed out of 353" (incl. build_release; live Rapfi
  tests skipped as before), "check-core-deps: OK", "check-cli-deps: OK", "check-format: OK",
  harness check 0 findings.
- Code: `core/standard_tags.{hpp,cpp}` (StandardReports: latest note per cell, field per key,
  latest progress; claims every `gomo.` tag), `core/session.*` (`standardReports()`, cleared in
  resetReports, kept out of customReports; `extension(name)`), `core/extension_file.*`
  (`extensionHelp`), `core/batch_runner.cpp` and `tui/shell.cpp`/`panels.*` (`help <ext>` shows
  args and doc), `core/view_models.*` (board notes, analysis rows), `wiring/engine_stack.*`
  (`setExtensionFrames`; frames on both the EngineStack and ProtocolStack Gomocup paths),
  `wiring/gomocup_protocol.*` (`gomocupExtensionFrames`, ABOUT guarded), `tui/main.cpp`.
  Tests: `tests/cli/ep10_test.cpp` (8 cases), `tests/cli/ep10_batch.sh` (real gomo-cli binary,
  `--script` over fake_gomocup). Mutation check: not claiming standard tags in Session fails
  ep10_tags; not passing the frames to GomocupEngine fails ep10_frames.
- User-visible check: `help vcn` through the real binary (ep10_batch); the TUI views were
  checked through FTXUI render snapshots of the real panels (board and analysis), not by
  driving the full-screen app.
- Docs: README extension-file section (doc, map, frame, standard-tag views); guide subsection
  "Describe the engine as data: a profile"; PDF rebuilt with latexmk (rc 0, no undefined
  references, no overfull boxes).
- Decisions (owner may review):
  - Board mark: the label's first printable ASCII character, `!` when none; under stones, the
    best move and the PV; only while analysisCurrent(). Notes, status and progress are listed in
    the Analysis panel (notes at most kMaxCustomRows, `+N more`).
  - A standard event missing a required field, and any other `gomo.` tag, is claimed and
    dropped (never a raw custom row).
  - gomo-cli's unknown-head hint stays "(command, parse, rule, layout)": it is pinned by the
    EP-06 goldens (`tests/fixtures/ep06/expected.err`) and the Don't forbids changing them.
    Fixing it needs an owner decision to re-record those goldens.
  - Frames with `--protocol gtp|katagomo`: one load message per frame
    (`file:line: frame '<name>' needs the Gomocup protocol; ignored`).
  - GCC 15 -O3 `free-nonheap-object` on copy-assigning a Value in StandardReports; built whole
    and moved instead (comment in the code, as BUILD-01).
- Reviewer (2026-11-30): changes needed, all low. Fixed: `add` doc (reserved prefix claimed),
  stale resetReports comment, README board-mark wording; added the PV case to the board test.
  Recorded: the unknown-head hint (above). Not tested: the analysisCurrent gate in Shell, frames
  on `openEngineLink` and after `engine restart` (both copy the options per generation).
- **Owner review (2026-12-01): approved.** The todo, its decisions above and its Claude-written
  features are accepted.

## Links
`docs/design/engine-profile.md`, `apps/gomo-cli/README.md`, `docs/guide/developer-guide.tex`
