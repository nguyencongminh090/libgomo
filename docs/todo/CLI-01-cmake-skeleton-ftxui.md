---
id: CLI-01-cmake-skeleton-ftxui
type: todo
size: M
status: backlog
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

## Links
`features/gomo-cli/planning.md`, `docs/adr/ADR-03-cli-tui-library.md`
