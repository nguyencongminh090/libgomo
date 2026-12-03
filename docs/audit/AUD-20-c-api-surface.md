---
id: AUD-20-c-api-surface
type: audit
size: M
status: active
owner: claude
created: 2026-12-03
supersedes: []
links: [WKR-13-c-api, language-bindings, ADR-06-single-thread-pump-and-scheduler, ADR-07-transport-write-lines, ADR-08-engine-capabilities-and-options, ADR-12-json-c-api-and-worker-transport, AUD-19-json-layer-schema]
---
# Handle-based JSON C API (`gomo_c`) surface and lifecycle

## Context

ADR-12 specifies a handle-based UTF-8 JSON C API (`gomo_create`, `gomo_destroy`, `gomo_set_rules`,
`gomo_set_options`, `gomo_start_search`, `gomo_feed_line`, `gomo_tick`, `gomo_stop`,
`gomo_capabilities`, `gomo_set_sink`, `gomo_poll`, `gomo_free`) over `gomo_json` (`AUD-19`) so
single-thread hosts such as a Web Worker (WKR-14) or native C callers can drive libgomo without a
struct ABI. WKR-13 defines the concrete `gomo_c` (`gomo::c`) target and verifies it natively before
WKR-14 compiles `gomo.wasm`.

## Decision

- **Target and C11 header (`gomo_c` / `gomo::c`):** `include/gomo/c/gomo.h` (pure ISO C11 header
  with `extern "C"` guard, verified with `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror`) and
  `src/c/gomo_c.cpp`. Links privately to `gomo::core`, `gomo::parse`, `gomo::profile`,
  `gomo::json`, `gomo::pump`, `gomo::deadline`, and `gomo::gomocup`. Completely thread-free when
  `GOMO_ENABLE_THREADS=OFF` and exported in `libgomoTargets` for both threaded and thread-free
  installs.
- **No exceptions across the C ABI:** every `extern "C"` entry point catches C++ exceptions and
  converts failures into JSON `ApiResult` errors (or `NULL` + `gomo_last_error()` for
  `gomo_create`).
- **Profile compilation in `gomo_create(profile_text)`:** `NULL` or empty text creates a default
  Gomocup engine. Non-empty text loads through `profile::load`, rejects both load errors and
  unknown directives, drops terminal-clashing shapes as errors (`dropGomocupTerminalShapes`), and
  wires parser, frames, request encoder, blocks, capabilities, options, fatal error matcher, and
  win-rate perspective. Any failure returns `NULL` and stores an `invalidProfile` `ApiResult` JSON
  retrievable via `gomo_last_error()` (thread-local in threaded builds, static in thread-free
  builds; cleared on the next successful `gomo_create`).
- **Transport symmetry (push and pull in both directions):**
  - Outgoing protocol units use a single-thread `UnitPumpTransport` that preserves ADR-07 blocks
    as one `'\n'`-joined unit per call (`BOARD\n...\nDONE`, `YXBLOCK\n...\nDONE`) and enforces the
    ADR-06 pump contract (lines fed inside a writer callback never re-enter the listener while
    writing). Callers either register `gomo_set_writer(h, cb, ud)` (returning `0` on success,
    non-zero for `transportFailed`) or leave it `NULL` and pull units with `gomo_poll_command(h)`.
  - Incoming `SearchEvent` JSON documents (carrying `schemaVersion: 1`, `sideToMove`, and derived
    `blackView` helpers under the profile's `WinratePerspective`) are pushed through
    `gomo_set_sink(h, cb, ud)` on `gomo_feed_line`/`gomo_tick`'s stack, or queued for
    `gomo_poll(h)` when no sink callback is registered.
  - Companion helpers `gomo_feed_closed`, `gomo_send_raw`, `gomo_state`, `gomo_engine_info`, and
    `gomo_schema_version` expose EOF teardown, raw lines (`ABOUT`), lifecycle state, learned
    identity, and the compiled schema version.
- **Clock and deadlines (`gomo_tick(h, now_ms)`):** drives an owned `ManualScheduler` beneath
  `DeadlineEngine`. Monotonic timestamps advance from origin `0`; timestamps earlier than the
  previous tick do not move time backwards. Callers using a non-zero clock origin (such as
  `performance.now()`) call `gomo_tick(h, now)` once before `gomo_start_search`.
- **String ownership and teardown:** returned strings live in the handle's return buffer (or
  static storage for `NULL`-handle `invalidHandle` errors) and stay valid until the next call on
  the same handle, `gomo_destroy`, or `gomo_free`. `gomo_free` is safe on any returned pointer or
  `NULL`. `gomo_destroy` suppresses sink callbacks and closes the transport while `DeadlineEngine`
  and `GomocupEngine` are both alive, preventing `DeadlineEngine::Relay` use-after-free.
- **Busy and error guards:** `gomo_set_rules`, `gomo_set_options`, and `gomo_start_search` all
  return `busy` during a running search and `notReady` when `desynced` or `closed`. `gomo_stop`
  returns `ApiResult` JSON with an extra `"result": "sent"|"unsupported"` field.

## Status

active

## Supersedes

none
