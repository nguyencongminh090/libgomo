---
id: CLI-01-cmake-skeleton-ftxui
type: todo
size: M
status: archived
owner: claude
created: 2026-11-28
supersedes: []
links: [gomo-cli, ADR-03-cli-tui-library]
planning: gomo-cli
---
# CMake skeleton for gomo-cli with vendored FTXUI

## Scope
Option `GOMO_BUILD_CLI` (OFF in CMakeLists.txt, ON in the `default` preset; `tsan` inherits). Vendor one FTXUI release tag in `third_party/ftxui/` per ADR-03 (sources, LICENSE, VERSION). Three empty targets `gomo_cli_core`, `gomo_cli_engine`, `gomo-cli` under `apps/gomo-cli/`; `gomo-cli --version` prints the version. `scripts/check-cli-deps.sh` (core/wiring include no `ftxui/`; core includes no `gomo/gomocup`, `gomo/process`, `gomo/gtp`, `gomo/katagomo`; nothing in `include/`, `src/` or the library CMake mentions `apps/`). Widen `check-format.sh` and `check-line-length.sh` to `apps/`. A tsan test that posts a wake event to FTXUI from another thread. `docs/design/gomo-cli.md` from the planning.

## Don't
No app behaviour yet. Do not edit the FTXUI copy. Do not change library targets.

## Traps
FTXUI must be SYSTEM and outside `gomo_enable_warnings`, or -Werror fails on its headers. A library-only configure must not reference FTXUI. If PostEvent is not thread-safe under tsan, stop: ADR-03 says it is superseded.

## Done-when
Features `CLI-01-*` in `docs/features.json` (`harness-track CLI-01`).

## Evidence
2026-11-28. FTXUI v7.0.3 (commit f921fad) vendored in `third_party/ftxui` (1.2 MB, tests and
examples left out, see its VERSION). All six CLI-01 `checked_by` commands passed: default build
with no warning; `gomo-cli --version` prints `gomo-cli 0.1.0`; `GOMO_BUILD_CLI=OFF` builds the
library with no FTXUI in the cache; `check-cli-deps.sh` OK (a probe FTXUI include in core made it
fail, rc=1); `cli01_wake` under tsan passed 5 runs in a row, 200 posts from a second thread;
format and line-length checks now cover `apps/`. Full default suite 121/121. The tsan build shows
only the known TSAN-01 libstdc++ warnings, none from CLI files. ADR-03 thread-safety check holds:
`App::PostEvent` goes through FTXUI's mutex-protected task queue (`app.cpp:1528`).

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
