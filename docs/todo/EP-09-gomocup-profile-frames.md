---
id: EP-09-gomocup-profile-frames
type: todo
size: M
status: done
owner: claude
created: 2026-11-30
supersedes: []
links: [ADR-05-engine-profile, EP-08-engine-profile-design, EP-07-frames-doc-standard-tags]
planning: engine-profile
---
# GomocupEngine assembles profile frames

## Scope
Split from EP-07 (2026-11-30). `gomo_gomocup`: GomocupEngine takes optional frames (a
`parse::Framer` and a frame-to-event mapper), fed on the reader thread before the line parser;
the Gomocup terminal lines are always terminal tests of that Framer. A builder from a profile
(`gomocupProfileFrames`, with a `protect` test as `gomocupProfileParser` has).

## Don't
Touch GtpEngine or KataGomoEngine (they keep Unsupported for profile frames).

## Traps
A frame interrupted by a terminal line is aborted (Framer rule); its events must not be lost:
its lines are parsed one by one and delivered before the terminal event, to the same sink. A
close does the same before its ErrorEvent. Feed every line, also with no sink, so the frame
state stays right.

## Done-when
Features in `docs/features.json` with `"todo": "EP-09"`, written when the todo starts.

## Evidence
- 2026-11-30, each feature's checked_by run as written after the review fixes, all exit 0:
  EP-09-frames, -abort, -profile: "100% tests passed, 0 tests failed out of 1"; EP-09-tsan:
  "... out of 14"; EP-09-suite: "100% tests passed, 0 tests failed out of 349" (live Rapfi tests
  skipped as before), "check-core-deps: OK", "check-cli-deps: OK", "check-format: OK", harness
  check 0 findings, no change under src/gtp, src/katagomo or their headers.
- Code: `include/gomo/gomocup/gomocup_engine.hpp` (`GomocupFrames`, fourth constructor
  argument), `src/gomocup/gomocup_engine.cpp` (`onLine` feeds the Framer first; `deliver`
  holds the old per-line rules; `replay` for an aborted frame; `onClosed` replays before the
  ErrorEvent), `gomocup_profile.{hpp,cpp}` (`gomocupProfileFrames`), `profile/frames.cpp`
  (`userFrames` refuses a repeated frame name). Tests: `tests/gomocup/gomocup_frames_test.cpp`
  (ep09_frames, ep09_abort, ep09_profile). Mutation check: dropping the abort replay fails
  ep09_abort.
- Decisions (owner may review):
  - A frame with no toEvent is read line by line at its close (nothing lost).
  - The Gomocup terminal test (parseGomocupLine) is added by both the engine and
    gomocupProfileFrames; ERROR lines are terminal there, so they abort a frame (and stay a
    MessageEvent, GOMO-04).
  - A frame still open when the running work ends without a terminal line (an Until ended by a
    line outside the frame, a failed write) keeps assembling: its event goes to the sink running
    at its close, or none (documented in the constructor; row `ep09_abort a frame open when an
    Until command ends outside it`). Handling it would mean running the Until predicate before
    deciding, i.e. twice per line; left as a documented rule (reviewer finding 3).
- Reviewer (2026-11-30): changes needed. Fixed: 1 (a repeated frame name shifted the event
  map; now an error in userFrames, rows in ep07_frame and ep09_profile), 2 (the builder now holds
  the Gomocup terminals itself; row added), 3 (documented and pinned, see above), 4 (a frame
  opened before the search and closed in it), 6 (toEvent doc); added an abort under a running
  Until command. Not changed: 5 (`onClosed` replays before `closed_` is set, so a replayed line
  that ends an Until with a queued command makes that command report "could not be sent"
  rather than "connection closed"; still one outcome).
- **Owner review (2026-12-01): approved.** The todo, its decisions above and its Claude-written
  features are accepted.

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
