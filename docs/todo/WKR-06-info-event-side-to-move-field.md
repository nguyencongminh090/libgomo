---
id: WKR-06-info-event-side-to-move-field
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [info-event-side-to-move, ADR-10-info-event-side-to-move]
planning: info-event-side-to-move
---
# InfoEvent sideToMove, pvCount and blackView

## Scope
Append `std::optional<Side> sideToMove` and `std::optional<int> pvCount` to `InfoEvent`; the adapters stamp `sideToMove` in `deliver` from the search position; add `blackView(score, side)` and a win-rate perspective declared in the profile.

## Don't
Parsers stay pure and take no position. Do not normalise stored scores.

## Traps
Append at the end so aggregate initialisation and `==` keep working; check the CLI and fixtures that build `InfoEvent`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
- Appended `std::optional<Side> sideToMove{}` and `std::optional<int> pvCount{}` to the end of `InfoEvent` in `include/gomo/core/search_event.hpp` (aggregate initialisation and defaulted `==` preserved).
- Stamped `InfoEvent::sideToMove` from `position_->sideToMove()` when a search position is active (empty for positionless `Command` executions) in `GomocupEngine::deliver` (`src/gomocup/gomocup_engine.cpp`), `GtpEngine::onLine` (`src/gtp/gtp_engine.cpp`, both analyze and custom-parser paths), and `KataGomoEngine::onLine` (`src/katagomo/katagomo_engine.cpp`); updated `gram07_engine_analysis` in `tests/gtp/gram07_gtp_engine_test.cpp` for the stamped side.
- Added `WinratePerspective` (`SideToMove | Black | White | Unknown`) and `blackView(Score, Side)` / `blackView(double, std::optional<Side>, WinratePerspective)` in `include/gomo/core/score.hpp`.
- Added `Profile::winratePerspective` (default `Unknown`) in `include/gomo/profile/profile.hpp` and profile head `winrate perspective=side-to-move|black|white|unknown` in `include/gomo/profile/loader.hpp` and `src/profile/loader.cpp`.
- Added tests `wkr06_core` (`tests/core/search_event_test.cpp`), `wkr06_profile` (`tests/profile/loader_test.cpp`), `wkr06_gomocup` (`tests/gomocup/gomocup_engine_test.cpp`), `wkr06_gtp` (`tests/gtp/gtp_engine_test.cpp`), and `wkr06_katagomo` (`tests/katagomo/katagomo_engine_test.cpp`).
- Verified (2026-12-02): `ctest --preset default -R smoke` (1/1 pass); `ctest --preset default -R 'wkr06_' --no-tests=error --output-on-failure` (5/5 pass); full `cmake --preset default && cmake --build --preset default && ctest --preset default --output-on-failure && scripts/check-core-deps.sh && scripts/check-format.sh && node scripts/harness/harness-check.mjs` passed 372/372 (including `build_release` -O3 -Werror and `dist01_install_consumer`, 7 optional live tests skipped), `check-core-deps: OK`, `check-format: OK`, `0 finding(s), 0 error(s)`. All four features (`WKR-06-stamp`, `WKR-06-blackview`, `WKR-06-compat`, `WKR-06-suite`) pass.

## Links
[ADR-10-info-event-side-to-move](../adr/ADR-10-info-event-side-to-move.md)
