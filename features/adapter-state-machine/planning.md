---
id: adapter-state-machine
type: planning
size: L
status: draft
owner: claude
created: 2026-11-29
supersedes: []
links: []
---
# Reusable state machine for line-protocol adapters

Size L: refactors the three adapters behind their public interface; hard to reverse.

## Goal
GomocupEngine, GtpEngine and KataGomoEngine each implement Busy, the command queue, the
stop/late-move race and Until commands. Extract that into one reusable base so a developer with a
custom engine supplies only: an encoder, a parser, and a predicate for the line that ends a search
or command.

## Non-goals
Changing protocol behaviour; every existing adapter test must keep passing unchanged.

## Constraints
Locking rules stay documented (reader thread vs caller thread; writes under the write lock,
see `src/gomocup/gomocup_engine.cpp`). TSan preset stays green.

## Options
## Decision
## Open questions
- Base class, policy template, or composition (an engine built from parts)?
- Can GTP's request/reply model and Gomocup's streaming model share one machine?
