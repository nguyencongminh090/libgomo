---
id: DIST-02-examples
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: []
planning: 
---
# Small runnable examples for library consumers

## Scope
An `examples/` folder, built when an option is on, with short programs: run one Gomocup search
against an engine binary, stop a search, add a custom parser rule with `chainParsers`, wrap an
engine in `DeadlineEngine`. Each builds in CI so it cannot rot.

## Don't
Duplicate the developer guide; link to it instead.

## Traps
Examples that need a real engine must not run in the default ctest; build only, or use the fake engine.

## Done-when
Features `DIST-02-build`, `-run`, `-off` and `-suite` in `docs/features.json` (written by Claude
on the owner's "do DIST-02", like DIST-01; the owner may want to glance at them).

## Evidence

- 2026-11-29: all four `checked_by` commands exit 0 (suite 328/328 with `build_release`, 7
  live Rapfi skips). `DIST-01-only-library` still passes: nothing in `examples/` is installed.
- The checks fail when broken: a custom rule that no longer matches fails `example_custom_parser`
  (regex not found); `deadline.cpp` with no turnTime times out `example_deadline` at 30 s; a
  stray non-`gomo/` include fails the `-build` include grep; configuring with
  `-DGOMO_BUILD_EXAMPLES=ON` fails the `-off` check (and registers the 4 tests with the CLI off).
- `build_release` first failed: `std::optional<SearchEvent>` copy in `stop.cpp` tripped the g++
  15 -O3 `free-nonheap-object` false positive (BUILD-01). The sink now keeps only the move and
  the error text.
- The 4 example tests also pass under the tsan preset with no report; a sanitizer report fails
  them (`FAIL_REGULAR_EXPRESSION`), since `PASS_REGULAR_EXPRESSION` ignores the exit code.
- Decisions: `fake_gomocup` moved out of the CLI-only block (built on any POSIX build) so the
  examples run without gomo-cli; the custom parser reads an invented line from
  `tests/fixtures/examples/vcf-line.txt`; `check-format.sh` now also checks `examples/`.
  No CI config exists, so "builds in CI" means the presets and `build_release`.

## Links
`docs/guide/developer-guide.tex`, `examples/README.md`
