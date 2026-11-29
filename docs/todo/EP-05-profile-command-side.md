---
id: EP-05-profile-command-side
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Build commands from a profile and its completion

## Scope
`encode::profileCommand` in `gomo_gomocup` (setup=, block=, terminator; today
`GomocupProtocol::extension`), `profile::completion` (today the `until=` predicate and
`matchesToken` in `Session`), GTP/KataGomo answer Unsupported.

## Don't
Move `ProtocolCommands` (planning library-use-case-layer); error classification is a callback.

## Traps
A terminal event must still end every Until command (Session's guard today).

## Done-when
Features in `docs/features.json` with `"todo": "EP-05"`, written when the todo starts.

## Evidence
- 2026-11-30: code `include/gomo/profile/completion.hpp`, `src/profile/completion.cpp`,
  `encode::gomocupSetupLines`/`gomocupWallLines` in `gomocup_encode.hpp`, `encode::profileCommand`
  in `gomocup_profile.hpp`. Tests: `tests/profile/completion_test.cpp` (ep05_completion, 40
  assertions), `tests/gomocup/gomocup_profile_command_test.cpp` (ep05_gomocup, 102, incl. three
  GomocupEngine::execute seam tests: token reply, move, ERROR via the callback, and ERROR with no
  callback staying Busy), `tests/cli/ep05_oracle_test.cpp` (ep05_oracle, 1373: 7 test commands +
  `rapfi.ext` x 36 requests: square/RECTSTART, empty/played, no layout/walls/walls+torus+portals+
  layout key, plain/extended/no-Gomocup-id rules).
- 2026-11-30, after the review fixes, each feature's checked_by run as written, all exit 0:
  EP-05-completion, EP-05-gomocup, EP-05-oracle: "100% tests passed, 0 tests failed out of 1";
  EP-05-deps: greps clean, "check-core-deps: OK", "check-cli-deps: OK", dist01_install_consumer
  passed; EP-05-suite: "100% tests passed, 0 tests failed out of 340" (build_release,
  style_doc_comments included; live Rapfi tests skipped as before), "check-format: OK". The first
  suite run failed cli01_deps: library comments named gomo-cli; reworded.
- Decisions not in the design sketch (design doc Interfaces updated; owner may review):
  - The layout-aware setup (`gomocupSetupLines`, walls, torus, portals, extension keys) moved to
    `gomo_gomocup` as `encode::gomocupSetupLines`/`gomocupWallLines`: `profileCommand` needs it
    and `defaultGomocupRequest` refuses any layout. Same bytes (`lex::formatInt` vs
    `std::to_string`), pinned by ep05_oracle.
  - `profileCommand` returns completion None; the caller sets `profile::completion(...)` (it has
    no error-reply classifier). It validates what gomo-cli's `commandArgs` checked before:
    count, type per ArgType, cells on the board, non-empty Coords, and also no control character
    in a String argument (a newline would inject a wire line) and `checkCommandDef`; all
    Unsupported (EngineError has no closer value).
  - `profile::matchesToken` is public: a token also matches a CustomEvent tag equal to it
    (gomo-cli's `--until about`); `Until::tokens` doc updated to say so.
  - `completion` with `until.error` and an empty callback matches no error reply.
- GTP/KataGomo: no library builder; gomo-cli's `ProtocolCommands::extension` default already
  answers Unsupported, now pinned by ep05_oracle.
  - A Double argument must be finite (NaN/inf would reach the wire as text); reviewer finding.
- Reviewer (2026-11-30): changes needed (Evidence lacked EP-05-deps/suite results); fixed. Also
  applied: Until::terminal doc says completion always ends on a terminal event; finite Double.
  Noted, not changed: completion parity with Session's private predicate rests on unit tests and
  the copied matchesToken (EP-06 removes the duplicate).
- Deferred to EP-06 on purpose (recorded in its Traps): gomo-cli keeps
  `GomocupProtocol::extension`, `gomocupSetupLines`, `wallLines` and Session's until predicate
  and `matchesToken` as the oracle.

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
