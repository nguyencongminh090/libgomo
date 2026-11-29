---
id: EP-04-profile-parse-side
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design]
planning: engine-profile
---
# Apply a profile's shapes to an adapter's parse side

## Scope
`profile::userShapes` into `Tier::User` through the adapter's `extraParser` seam; the Gomocup
terminal-sample warnings (today `checkGomocupParseRules`) move into `gomo_gomocup`.

## Don't
Change ShapeSet tiers or the adapters' built-in shapes.

## Traps
Reader threads share the compiled shapes: build them once, immutable afterwards.

## Done-when
Features in `docs/features.json` with `"todo": "EP-04"`, written when the todo starts.

## Evidence
- 2026-11-30: all five `EP-04-*` features exit 0, rerun after the review fixes (suite: 337
  ctest entries incl. `build_release`, `dist01_install_consumer`, `style_doc_comments`; deps,
  cli-deps and format checks). The `ep04_*` tests also pass under the tsan preset (two-thread
  cases). Code: `include/gomo/profile/shapes.hpp`, `src/profile/shapes.cpp`,
  `include/gomo/gomocup/gomocup_profile.hpp`, `src/gomocup/gomocup_profile.cpp`; gomo_gomocup
  links gomo::profile (ADR-05 consequence). Tests: `tests/profile/shapes_test.cpp`,
  `tests/gomocup/gomocup_profile_test.cpp` (incl. a GomocupEngine seam test),
  `tests/cli/ep04_oracle_test.cpp` (gomo-cli's current extensionLineParser and
  checkGomocupParseRules vs the library, on kRules + `rapfi.ext` and the Rapfi fixtures).
- Decisions not in the design sketch (design doc interfaces updated; owner may review):
  - `userShapes` returns `std::expected<..., std::string>`: a hand-built bad shape (checkShapeDef,
    regex, group count) is an error naming it, never an exception.
  - `profileWarnings(const Profile&)` became `dropGomocupTerminalShapes(Profile&)`: removes and
    reports, as gomo-cli's check does (a pattern that does not compile is kept for userShapes).
  - New `gomocupProfileParser(profile, protect)`: user shapes behind a Tier::Terminal guard
    (parseGomocupLine terminal lines); `protect` lets an app guard its ABOUT reply (gomo-cli's
    parseAboutLine stays in the app).
  - An unmatched optional group: empty text for a Custom map (gomo-cli parity), left out for
    Info/Message maps (as toEvent's doc says). Reviewer finding, fixed with a test.
  - The 9 terminal samples moved to gomo_gomocup; gomo-cli's `gomocupTerminalSamples` forwards.
- Deferred to EP-06 on purpose: gomo-cli keeps its own `checkGomocupParseRules` and
  `extensionLineParser` (on `ExtParseRule`) as the oracle until it runs on the library profile.
- Reviewer (2026-11-30): changes needed (empty Evidence, toEvent doc vs empty text, `protect`
  thread-safety doc, no engine-level seam test, EP-06 deferral unrecorded); all addressed.

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
