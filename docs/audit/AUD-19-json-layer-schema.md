---
id: AUD-19-json-layer-schema
type: audit
size: M
status: active
owner: claude
created: 2026-12-03
supersedes: []
links: [WKR-12-json-layer, language-bindings, ADR-10-info-event-side-to-move, ADR-12-json-c-api-and-worker-transport]
---
# gomo_json writer, reader and v1 JSON schema

## Context

ADR-12 selects a hand-written JSON writer and a small reader inside a dedicated `gomo_json` target
(`gomo::json`), with versioned UTF-8 JSON documents carrying an integer `schemaVersion`, `sideToMove`
and Black-view helpers on `info` events (ADR-10), and a +0.5 MB raw `.wasm` budget with the adapter.
WKR-12 defines the concrete `gomo_json` API and schema v1 before WKR-13 wires the handle-based C API.

## Decision

- **Module boundary (`gomo_json` / `gomo::json`):** links only `gomo::core`; pure, thread-free,
  I/O-free, exception-free (uses `<charconv>` and `std::expected<T, JsonError>`, compiles with
  `-fno-exceptions`). Exported in both threaded and thread-free (`GOMO_ENABLE_THREADS=OFF`) CMake
  installs.
- **Writer (`gomo/json/writer.hpp`):** compact RFC 8259 streaming builder with zero nesting stack
  allocation, control-character `\u00XX` escaping, `std::to_chars` shortest round-trip numbers, and
  `null` fallback for non-finite doubles so output is always valid JSON.
- **Reader (`gomo/json/reader.hpp`):** strict RFC 8259 recursive-descent parser with a default
  nesting cap (`kMaxNestingDepth = 64`), UTF-16 surrogate-pair decoding (rejecting lone surrogates),
  exact `std::int64_t` storage for integers (falling back to `double` for floats/overflow), and
  `std::vector<std::pair<std::string, JsonValue>>` objects (avoiding `std::map` template bloat at
  `-Oz`; last key wins on lookup).
- **Schema v1 (`kSchemaVersion = 1`, `gomo/json/schema.hpp`):**
  - Every written top-level document starts with `"schemaVersion": 1`. Readers validate
    `schemaVersion` when present (returning `JsonErrorCode::UnsupportedVersion` on mismatch) and
    ignore unknown optional fields for forward-compatible additive changes.
  - **Events (`SearchEvent`, `"type"` discriminator):**
    - `"info"`: optional `depth`, `nodes`, `score`, `elapsedMs`, `principalVariation`, `candidates`,
      `sideToMove` (`"black"|"white"`), `pvCount`, plus derived `"blackView":{"score":...}` when
      `score` and `sideToMove` are set. Each candidate carries optional `rank`, `move`, `score`,
      `visits`, `winrate`, `drawrate`, `principalVariation`, and derived
      `"blackView":{"score"?:..., "winrate"?:...}` computed via `gomo::blackView` under the supplied
      `WinratePerspective` (omitting `winrate` when `Unknown`).
    - `"bestMove"`: `coord` (`{"x":int,"y":int}`).
    - `"swap"`, `"pass"`, `"resign"`: discriminator only.
    - `"error"`: `message`; `"message"`: `text`.
    - `"unparsed"`: `line` plus optional `tokens` (`GuessedToken[]`).
    - `"custom"`: `tag` plus ordered `fields` (`[{"key":..., "type":..., "value":...}]`) preserving
      order and duplicate keys.
  - **`Score`:** `{"kind":"eval"|"mateIn"|"matedIn","value":int}` or
    `{"kind":"mateUnknown"|"matedUnknown"}` (omits `"value"` so unknown mate distance is never read
    as `0`, ADR-10).
  - **`Value`:** written in lossless tagged form `{"type":"bool|int|double|string|coord|move|coords|moves|score","value":...}`
    so all 9 alternatives (including integral `double` and empty `coords`/`moves`) round-trip
    losslessly; readers also accept plain untagged JSON values for ergonomic JS caller input
    (`options`, `extensions`).
  - **Core types & API results:**
    - `Rules`: `board` (`"freestyle"|"standard"|"renju"`), `opening` (`"free"|"swap1"|"swap2"`),
      optional `maxMoves` (validated `> 0`), optional `extensions`.
    - `Position`: `width`, `height`, optional `layout` (`torus`, `blocked`, `portals` as
      `[[Coord,Coord],...]`, `extensions`), and `moves` (written with `x`, `y`, `side`; reader
      accepts optional `side` and validates turn order plus `Position::create`/`Position::play`).
    - `Limits`: optional `turnTimeMs`, `matchTimeMs`, `maxDepth`, `maxNodes`.
    - `Capabilities`: `canStop`, `blocksHost`, `enforceableDeadline`, `rectangularBoards`,
      `maxMultiPv`, `analysisCommand`.
    - `EngineInfo`: `name`, `version`, `author`.
    - `ApiResult`: `ok`, `code` (`"ok"|"unsupported"|"busy"|"notReady"|"transportFailed"|"invalidJson"|"invalidHandle"|"invalidProfile"`),
      optional `message`.
    - `Options`: `{"schemaVersion":1,"options":{...}}`.

## Status

active

## Supersedes

none
