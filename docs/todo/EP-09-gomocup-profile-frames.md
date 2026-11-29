---
id: EP-09-gomocup-profile-frames
type: todo
size: M
status: backlog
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

## Links
`docs/design/engine-profile.md`, `docs/adr/ADR-05-engine-profile.md`,
`features/engine-profile/planning.md`
