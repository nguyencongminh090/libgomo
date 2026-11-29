---
id: EP-06-cli-on-library-profile
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# gomo-cli runs on the library profile

## Scope
gomo-cli loads `--ext` through `profile::load`, keeps `rule`/`layout`, CLI cell notation and its
built-in name check, and drops its own command/parse-rule syntax and regex wiring.

## Don't
Edit the existing extension tests to make them pass; existing `.ext` files must load unchanged.

## Traps
Feature `EP-06-boundary` (written in EP-01) is the proof; run it last.
Owner decision 2026-11-30 (option c): the `tests/cli/` files that use `ExtCommandDef`,
`ExtParseRule`, `parseExtensionFile` or `checkGomocupParseRules` (cli23, cli24, custom_panel,
extension_file, extension_session, gram08_rules, gram10_info, legacy_ext_rules) keep compiling
against a frozen legacy copy of those types in `tests/`, as GRAM-08 did with
`legacy_ext_rules`; the gate greps `apps/gomo-cli` only. New EP-06 tests load the same `.ext`
files through `profile::load` and compare with the legacy copy, so the old tests stay the oracle.
From EP-05: gomo-cli's `GomocupProtocol::extension`, `gomocupSetupLines`, `wallLines` and
`Session`'s `until` predicate / `matchesToken` are still its own (the `ep05_oracle` reference).
Switch them to `encode::profileCommand`, `encode::gomocupSetupLines`/`gomocupWallLines` and
`profile::completion`/`matchesToken` (keep `RequestSink::until`'s cancel/nudge wrapper in the
app), and move `ep05_oracle` onto a frozen copy like `ep03_oracle`/`ep04_oracle`.

## Done-when
Features in `docs/features.json` with `"todo": "EP-06"`, written when the todo starts.

## Evidence
- 2026-11-30: code `apps/gomo-cli/core/extension_file.{hpp,cpp}` (now `loadExtensionFile` on
  `profile::load` with `cliLoadChecks`, `rule`/`layout` from the unknown lines, errors merged back
  into line order; `commandArgs` on `profile::CommandDef`), `core/session.*` (`profile::completion`,
  `profile::matchesToken`), `core/protocol.*` (`extension(profile::CommandDef...)`),
  `wiring/gomocup_protocol.*` (`encode::profileCommand`, `encode::gomocupSetupLines` /
  `gomocupWallLines`, `gomocupExtensionParser` = `gomocupProfileParser(profile, parseAboutLine)`),
  `tui/main.cpp` (`dropGomocupTerminalShapes`; a parser error is reported). Removed from gomo-cli:
  `ExtType/ExtSource/ExtUntil/ExtCommandDef/ExtField/ExtParseRule/ExtError`, `parseExtensionFile`,
  `fieldValue`, `checkGomocupParseRules`, `extensionLineParser`, `gomocupTerminalSamples`,
  `gomocupSetupLines`, `wallLines`, Session's `matchesToken` and until predicate.
- Frozen copy (owner option c): `tests/cli/legacy/extension_file.*` and `gomocup_protocol.*`
  (namespace `gomo::cli::legacy_ext`, since `gomo::cli::legacy` already holds GRAM-08's frozen
  `extensionLineParser` with the same signature), plus `to_profile.*` (not frozen) to feed the
  old definitions to the app. In the old tests only include lines, `using`/alias lines and
  qualifiers changed (`git diff -U0 37c6333~1 37c6333 -- tests/cli` shows no assertion whose
  expected value changed); session tests call `setExtensions(toProfile(ext).commands)` and keep
  the frozen parser; `ep05_oracle` compares with the frozen builder; `gram10_setup` now calls
  `encode::gomocupSetupLines` (what gomo-cli runs) against its frozen lines.
- Tests: `ep06_batch` (gomo-cli `--script` over `fake_gomocup` through a stdin-logging wrapper,
  rapfi.ext + `tests/fixtures/ep06/good.ext` + `bad.ext` + a missing file; goldens recorded from
  the pre-EP-06 binary in commit 48a867a, passed unchanged after the migration);
  `tests/cli/ep06_test.cpp` (ep06_loader, ep06_wiring: 7 cases, 2477 assertions). Mutation check:
  removing the error re-sort fails ep06_loader and ep06_batch.
- 2026-11-30, each feature's checked_by run as written, all exit 0: EP-06-batch, -loader,
  -wiring: "100% tests passed, 0 tests failed out of 1"; EP-06-legacy: "... out of 31";
  EP-06-suite: "100% tests passed, 0 tests failed out of 343" (build_release, style_doc_comments,
  ctest coverage included; live Rapfi tests skipped as before), "check-core-deps: OK",
  "check-cli-deps: OK", "check-format: OK"; EP-06-boundary (last): greps clean,
  "check-core-deps: OK".
- EP-06-legacy checked_by changed during the todo (Claude wrote it at todo start): the first
  version grepped every `tests/cli` file using old names for the app header and so also hit the
  new `ep06_test.cpp`, which must include both to compare them. It now names the old test files
  and requires each to include the legacy header and not the app one (stricter for them).
- Intended differences (owner may review), each an explicit ep06 row:
  - a parse rule naming a field twice is now rejected (`r: field 'x' declared twice`; EP-03);
  - `GomocupProtocol::extension` refuses arguments that do not fit the definition (Unsupported,
    via `encode::profileCommand`); the old builder formatted anything. Session types arguments
    with `commandArgs` first, so only the next case reaches it from gomo-cli; `gram10_extension`
    built a def without `args` but passed one, so it now runs on the frozen builder (assertion
    unchanged; see the owner questions below).
  - a String argument holding a control byte or DEL (the tokenizer keeps a quoted tab and any
    other such byte): the old builder sent it, now Session answers Unsupported and sends nothing
    (reviewer finding; row `ep06_wiring intended difference, a String argument ...`).
- Decisions: the extension parser is built for every protocol, as before (the old code did not
  narrow it to Gomocup); `gomocupExtensionParser` errors (a shape that does not compile) are
  reported like load errors. The README points at `gomo/profile/loader.hpp` for the syntax.
- Reviewer (2026-11-30): changes needed. Fixed: the control-character difference was undeclared
  and untested (row added, claim above corrected); stale header of `ep05_oracle_test.cpp`.
  Checked: the Gomocup-only drop in `main.cpp` matches the pre-EP-06 code. Noted, not changed:
  the cli09/cli14 session rigs keep the frozen parser (the app parser runs live in ep06_batch and
  line by line in ep06_wiring).
- **Owner decisions (2026-11-30): both accepted** (the `gram10_extension` retarget to the
  frozen builder; the Claude-written EP-06 features and the rescoped EP-06-legacy check):
  1. `gram10_extension` retargeted to the frozen builder. The reviewer reads this as against the
     Don't (option c covers frozen types, not a swapped unit under test). Alternatives: accept
     it; or let the test declare `args=int` (an edit of its setup, same expected lines) so it
     checks gomo-cli's `GomocupProtocol::extension` again.
  2. Feature edits without the owner (tracking-files rule): the six EP-06 features were written
     by Claude at todo start (as in EP-03..EP-05), and EP-06-legacy's checked_by was rescoped
     mid-todo (see above). Approve or change them.
- No superseding ADR written (option c and ADR-05's "extension tests are the safety net" stay
  the owner's call, as recorded in the Traps).

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
