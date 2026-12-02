---
id: WKR-05-score-mate-unknown
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [info-event-side-to-move, ADR-10-info-event-side-to-move]
planning: info-event-side-to-move
---
# Score kinds MateUnknown and MatedUnknown

## Scope
Add `Score::Kind::MateUnknown` and `MatedUnknown`; the Gomocup parser maps `ev +M*` / `-M*` to them. Update every `switch` over `Score::Kind` (CLI view models) and the JSON/text renderers.

## Don't
No other parser change. No new `SearchEvent` alternative.

## Traps
Warnings-as-errors will list the switches; `value` is unused for the new kinds.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
- Added `Score::Kind::MateUnknown` and `Score::Kind::MatedUnknown` in `include/gomo/core/score.hpp` (`value` unused).
- Updated `lex::parseScore` and `lex::formatScore` in `include/gomo/core/token.hpp` and `src/core/token.cpp` (exhaustive `switch`) so `+M*` / `-M*` parse and round-trip; `parseGomocupLine` picks them up via `TokenKind::Score` and `lex::parseScore` without touching other parsers.
- Updated `gomo::cli::formatScore` in `apps/gomo-cli/core/view_models.hpp` and `apps/gomo-cli/core/view_models.cpp` (used by TUI, plain batch and JSONL batch renderers).
- Added tests `wkr05_score` (`tests/core/token_test.cpp`), `wkr05_parse` (`tests/parse/gomocup_parser_test.cpp`), and `wkr05_cli` (`tests/cli/analysis_test.cpp`).
- Verified (2026-12-02): `ctest --preset default -R smoke` (1/1 pass); `ctest --preset default -R 'wkr05_' --no-tests=error --output-on-failure` (3/3 pass); real `gomo-cli --batch --json` against `fake_gomocup --replay` emitted `{"type":"bestmove","move":"h8","depth":"2","score":"+M*"}` and `{"type":"bestmove","move":"g9","depth":"2","score":"-M*"}`; full `cmake --preset default && cmake --build --preset default && ctest --preset default --output-on-failure && scripts/check-core-deps.sh && scripts/check-format.sh && node scripts/harness/harness-check.mjs` passed 372/372 (including `build_release` -O3 -Werror and `dist01_install_consumer`, 7 optional live tests skipped), `check-core-deps: OK`, `check-format: OK`, `0 finding(s), 0 error(s)`. All three features (`WKR-05-parse`, `WKR-05-switches`, `WKR-05-suite`) pass.

## Links
[ADR-10-info-event-side-to-move](../adr/ADR-10-info-event-side-to-move.md)
