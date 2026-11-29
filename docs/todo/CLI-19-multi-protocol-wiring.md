---
id: CLI-19-multi-protocol-wiring
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2, CLI-18-protocol-neutral-core-deps-io]
planning: gomo-cli-v2
---
# Multi-protocol wiring (gomocup, gtp, katagomo)

## Scope
- Add `--protocol <gomocup|gtp|katagomo>` (default `gomocup`) to `Config` and `parseArgs()`.
- Introduce a protocol factory/registry in `apps/gomo-cli/wiring/` building `EngineLink` over
  `GomocupEngine`, `GtpEngine`, and `KataGomoEngine`.
- Implement `ProtocolCommands` adapters for GTP and KataGomo and cover them with fake-transport
  session tests.

## Don't
- Do not change library adapters (`src/gtp/`, `src/katagomo/`, `src/gomocup/`).
- Do not require live GTP or KataGomo binaries in ctest.

## Traps
- GTP `CommandPort` supports `None` only and `GtpEngine::stop()` is a no-op; `ProtocolCommands`
  must reflect these accurately.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-19`.

## Evidence
2026-11-29:
- Added `Protocol { Gomocup, Gtp, KataGomo }` and `--protocol <gomocup|gtp|katagomo>` (default
  `gomocup`) to `core/cli_args.hpp` and `core/cli_args.cpp`.
- Added `wiring/gtp_protocol.{hpp,cpp}` (`GtpProtocol`) and `wiring/katagomo_protocol.{hpp,cpp}`
  (`KataGomoProtocol`), accurately reflecting GTP's `Command::None`-only `CommandPort`,
  unsupported `analyze()`, and `supports(Rules)`.
- Added `openEngineLink()` (transport-injectable multi-protocol `ProtocolStack`) and
  `engineFactory()` in `wiring/engine_stack.{hpp,cpp}`, linked `gomo::gtp` and `gomo::katagomo` to
  `gomo_cli_engine`, and switched `tui/main.cpp` to `engineFactory()`.
- Verification:
  - `ctest --preset default --no-tests=error --output-on-failure -R '^cli19_'`: 4/4 passed.
  - `ctest --preset default --output-on-failure`: 231/231 passed (7 live skipped).
  - `cmake --build --preset tsan && ctest --preset tsan --no-tests=error --output-on-failure -R '^cli19_'`: 4/4 passed (0 races).
  - All dep, format, line-length, doc-comment, ctest-coverage, and harness checks passed.

## Links
`features/gomo-cli-v2/planning.md`, `apps/gomo-cli/wiring/engine_stack.hpp`
