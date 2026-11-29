---
id: CLI-26-v2-docs-tsan-verification
type: todo
size: M
status: done
owner: antigravity
created: 2026-11-29
supersedes: []
links: [gomo-cli-v2, CLI-11-gomo-cli-design]
planning: gomo-cli-v2
---
# Update docs and run tsan + live verification for gomo-cli v2

## Scope
- Update `docs/design/gomo-cli.md` and `README.md` to reflect the v2 TUI, flags, batch mode, and
  multi-protocol wiring.
- Run full test suite, `ctest --preset tsan -R '^cli'`, format/line-length/doc-comment/dep checks,
  and a live verification report in `docs/reports/` against Rapfi V2 (if available).

## Don't
- Do not leave stale screenshots, outdated key hints, or undocumented flags in `README.md`.

## Traps
- Keep `docs/design/gomo-cli.md` aligned with `scripts/check-cli-deps.sh`.

## Done-when
Acceptance lives in `docs/features.json` once the owner adds features for `CLI-26`.

## Evidence
2026-11-29:
- Updated `docs/design/gomo-cli.md` with v2 multi-protocol wiring (`gomocup`, `gtp`, `katagomo`),
  enforced `tui/` dep boundary, `ProtocolCommands::supports(Rules)`, `tui::FileIo`, headless batch
  runner, and owner-approved v2 decisions.
- Updated `README.md` (`#gomo-cli`) with all v2 flags, defaults, keybindings, mouse support,
  command aliases, `:help`, and headless batch mode examples.
- Recorded live Rapfi V2 verification (both `--batch --json` and interactive TUI via `script`) in
  `docs/reports/gomo-cli-v2-live-2026-11-29.md`; confirmed zero orphan `pbrain-rapfi` processes.
- Verification:
  - `ctest --preset default --output-on-failure`: 252/252 passed (7 live skipped).
  - `ctest --preset tsan -R '^cli' --output-on-failure`: 133/133 passed (0 races).
  - `scripts/check-core-deps.sh`, `scripts/check-cli-deps.sh`, `scripts/check-format.sh`,
    `scripts/check-line-length.sh`, `scripts/check-doc-comments.sh`,
    `scripts/check-ctest-coverage.sh build/default`, `node scripts/harness/harness-check.mjs`: all passed.

## Links
`features/gomo-cli-v2/planning.md`, `docs/design/gomo-cli.md`, `README.md`
