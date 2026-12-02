---
id: AUD-17-profile-fatal-desync
type: audit
size: M
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [WKR-10-fatal-desync, ADR-08-engine-capabilities-and-options]
---
# Profile fatal error syntax and Desynced state

## Context

ADR-08 approves profile-declared fatal error patterns and an adapter `Desynced` state entered only
on an explicit engine `ERROR` line, while preserving GOMO-04's non-terminal `ERROR` rule for all
other patterns. WKR-10 defines the concrete profile syntax, core state surface and Gomocup adapter
transitions.

## Decision

- Use `fatal regex="<ECMAScript>"` in the profile loader. Each valid line appends a `FatalErrorDef`
  to `Profile::fatalErrors` and layers across `profile::load` calls. Empty, missing or invalid
  regexes, unknown keys and repeated `regex=` keys are load errors.
- Compile `Profile::fatalErrors` once via `profile::fatalErrorMatcher` (and
  `gomocupProfileFatalErrors`) into an immutable, thread-safe `FatalErrorMatcher`
  (`std::function<bool(std::string_view)>`), empty when no fatal patterns are declared. This keeps
  `GomocupEngine` free of `<regex>` and matches lines with `std::regex_search`.
- Add `EngineState { Ready, Busy, Desynced, Closed }` to `gomo/core/engine_port.hpp` and a
  defaulted virtual `EnginePort::state()` returning `EngineState::Ready`, overridden by
  `GomocupEngine`, `GtpEngine`, `KataGomoEngine` and `DeadlineEngine`.
- `GomocupEngine` evaluates `fatalError_` on the reader thread outside its lock only when both the
  parsed event and `parse::parseGomocupLine(line)` produce `ErrorEvent`, so `MESSAGE` lines,
  unparsed text and custom parser errors never enter `Desynced`. Non-matching `ERROR` lines remain
  non-terminal `MessageEvent`s (GOMO-04).
- A matching fatal `ERROR` line marks the adapter `Desynced` (even while idle), ends any running
  search or `Until` command with `ErrorEvent{"engine desynced: " + line}`, drops any queued forced
  command with an `ErrorEvent` without writing to the stream, and causes later `startSearch`,
  `execute` and `setOption` calls to return `EngineError::NotReady` without writing until the
  transport is replaced. Closing the transport transitions `state()` to `EngineState::Closed`.

## Status

Active.
