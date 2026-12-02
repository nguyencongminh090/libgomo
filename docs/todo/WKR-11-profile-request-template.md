---
id: WKR-11-profile-request-template
type: todo
size: M
status: done
owner: claude
created: 2026-12-02
supersedes: []
links: [profile-request-encoder, ADR-09-profile-request-encoding, AUD-18-profile-request-template]
planning: profile-request-encoder
---
# Profile request template for Rapfi V3

## Scope
Describe the search script in the profile: ordered steps with conditions, rule table (`caro` to `INFO rule 8`), RECTSTART, walls (`x,y,3` in every block), portals, torus, and `rootExclusions` (`YXBLOCKRESET`, then `YXBLOCK`, then `DONE`; empty list writes no `YXBLOCK`). Keep `RequestEncoder` as the escape hatch.

## Don't
No rule logic in core. No first-move zones. Only Rapfi V3 in the first step.

## Traps
Depends on WKR-04 and WKR-09. AUD-08: `YXBLOCK` survives `START`.

## Done-when
Features are in `docs/features.json` (added by the owner 2026-12-02). A feature checked by `ctest -R <prefix>` needs CTest entries or doctest cases named with that prefix, e.g. `wkr01_`; create the files the other checks name (scripts, fix-log, note).

## Evidence
- Added `SearchRequest::rootExclusions` and `kRootExclusionsOption` in `gomo_core`, declarative
  `RequestTemplate` (`RuleMapping`, `LineStep`, `ForEachStep`, `LimitsStep`, `BlockStep`,
  `encodeRequest`, `requestEncoder`) and `rule-map` / `request` loader heads in `gomo_profile`,
  `gomocupProfileRequestEncoder` / `gomocupProfileBlocks` and `setOption("rootExclusions", ...)` in
  `gomo_gomocup`, the Rapfi V3 template in `apps/gomo-cli/examples/rapfi-v3.ext`, and `gomo-cli`
  wiring. Recorded design choices in [AUD-18-profile-request-template](../audit/AUD-18-profile-request-template.md).
- `ctest --preset default -R 'wkr11_' --no-tests=error --output-on-failure`: 3/3 passed
  (`wkr11_loader`, `wkr11_script`, `wkr11_root_exclusions`).
- `ctest --preset tsan -R 'wkr11_' --no-tests=error --output-on-failure`: 3/3 passed with no TSan
  warnings.
- `scripts/check-thread-free-deps.sh`: OK (thread-free install + consumer test + header/link check).
- Live Rapfi V3 (`gomo-cli --batch --json --ext apps/gomo-cli/examples/rapfi-v3.ext`) returned legal
  moves for both a 15x15 Caro + wall + portal + torus search and a 15x10 rectangular Caro + wall
  search.
- Full `WKR-11-suite`: 384/384 CTest passed (including `build_release`, `dist01_install_consumer`,
  `ctest_coverage`, `style_format`, `style_doc_comments`, `style_line_length`, 7 optional live
  skipped), `scripts/check-core-deps.sh` OK, `scripts/check-format.sh` OK, and
  `node scripts/harness/harness-check.mjs` passed with 0 findings.

## Links
[ADR-09-profile-request-encoding](../adr/ADR-09-profile-request-encoding.md)
[AUD-18-profile-request-template](../audit/AUD-18-profile-request-template.md)
