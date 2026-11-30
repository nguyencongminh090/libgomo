---
id: AUD-13-engine-destructor-closes-transport
type: audit
size: M
status: active
owner: claude
created: 2026-12-01
supersedes: []
links: [LIVE-04-engine-destructor-closes-transport, LIVE-02-ext09-live-abort-on-failure]
---
# Audit: an engine's destructor closes the transport it opened
A non-bug decision or review. Immutable; supersede it with a new one.

## Context
Two library contracts, each right on its own, only hold together if the transport is closed
before the engine dies: `Transport::start` says the listener outlives the transport, and
`GomocupEngine`, `GtpEngine` and `KataGomoEngine` say the transport outlives the engine (the
engine is the listener). Nothing said so. LIVE-02 hit it: a throw destroyed the engine first,
then `~ProcessTransport` closed and its reader delivered `onClosed` to the dead engine (pure
virtual call). That fix was test-only (`test::CloseOnUnwind`); library users could still hit it.

Options weighed on 2026-12-01:
- A. Document "close the transport before destroying the engine". Cheap; a slip is a crash.
- B. The engine destructor closes the transport. Safe by default for the natural declaration
  order (transport, then engine); no interface change.
- C. `Transport` lets a listener detach. Cleanest split, but changes an interface with 19
  implementations: size L.
- D. The engine owns the transport. Breaks the CLI wiring (`RawLogTransport` wraps the
  transport, the session builds the stack): size L.

## Decision
B + A, chosen by the owner. Each engine closes its transport in its destructor once open()
succeeded; the class comment says so and keeps the rules B does not remove: the transport still
outlives the engine, sinks outlive the engine (the close may deliver "engine connection closed"),
and the engine is not destroyed under a lock a sink callback takes (close() may join the reader).

Why B costs little: `start()` succeeds once and the engine is the listener, so once the engine
dies the transport cannot be used again; `close()` is idempotent, so callers that close first
are unchanged. An engine that never opened leaves the transport alone (it has no listener).
C stays possible later on top of B.

Checked by `live04_*` (no `CloseOnUnwind`; default and tsan). With the close removed,
`live04_gomocup` aborts with "pure virtual method called".

## Status
active

## Supersedes
none
