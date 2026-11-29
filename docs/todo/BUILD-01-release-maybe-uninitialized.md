---
id: BUILD-01-release-maybe-uninitialized
type: todo
size: M
status: done
owner: claude
created: 2026-11-29
supersedes: []
links: []
planning: 
---
# Release build fails with -Werror on GCC 15 maybe-uninitialized

## Scope
`cmake -DCMAKE_BUILD_TYPE=Release -DGOMO_WARNINGS_AS_ERRORS=ON` fails on g++ 15 with
`-Werror=maybe-uninitialized` in `src/katagomo/katagomo_engine.cpp:147` and
`src/gomocup/gomocup_engine.cpp`: the `std::function` inside `Command::Until`, held in the
`completion` variant of `Queued`, is reported as possibly uninitialized when `Queued{...}` is
built and moved. Debug builds pass. Find whether this is a GCC -O3 false positive or a real
lifetime issue, fix it at the source, and add a Release build with warnings as errors to CI
or a ctest entry so it cannot regress.

## Don't
Silence it globally (no project-wide `-Wno-maybe-uninitialized`).

## Traps
Only shows at -O2/-O3 after inlining; the Debug preset never sees it.

## Done-when
Features in `docs/features.json` with `"todo": "BUILD-01"` (written by Claude on the owner's "do BUILD-01", GRAM-10 precedent) all pass.

## Evidence
2026-11-29 reproduction (g++ 15.2.0, `-O3 -DNDEBUG -Werror`, `cmake --build build/release -- -k 0`):
11 objects fail, not 2. Library: `gomocup_engine.cpp:171`, `katagomo_engine.cpp:147`,
`deadline_engine.cpp:155` (maybe-uninitialized, std::function `_M_manager` in the EH cleanup of
the `Command::Completion` variant copy-ctor), `blocking_search.cpp` (free-nonheap-object via
`Command` copy, `command_port.hpp:19`). Tests: `extension_file_test.cpp:264`,
`gram10_info_test.cpp:88`, `session_test.cpp:503,534`, `gtp_engine_test.cpp:700-720`,
`katagomo_engine_test.cpp:283-302` (maybe-uninitialized in `stl_tree.h:1383` while building a
`SearchRequest`/`Rules` temporary), `deadline_command_test.cpp`, `gtp_command_test.cpp`
(`Command` copy).

GCC false positive, not a lifetime bug: this std-only file warns at -O2 and -O3
(`g++ -std=c++23 -O2 -Wall -Wextra -c min.cpp`):
```cpp
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>
struct A {}; struct B {}; struct U { std::function<bool(const std::string&)> done{}; };
using V = std::variant<A, B, U>;
struct Q { std::vector<std::string> lines; V completion; void* sink; bool a; };
std::optional<Q> q;
void f(const V& c, std::vector<std::string> lines, void* s) { q = Q{std::move(lines), c, s, true}; }
```
Building `Q` with a default completion and copy-assigning `c` into the local before moving it
into `q` gives no warning (same file). Scope grew from 2 files to 11; owner chose "reshape the
code" over pragmas or -Wno-error for tests. Correction: `blocking_search.cpp` is the SearchEvent
copy-assign (`outcome_.terminal = event`, a `Value` variant inside), not a Command copy.

Fix (each site commented `BUILD-01`): local + copy-assign completion + move (gomocup, katagomo);
DeadlineEngine copies Command field by field and assigns completion last (whole-Command copy and
copy-assign both still warned; the comment says to keep the field list in step); blocking_search
copies then moves; tests use `tests/support/search_requests.hpp` (`gomo::test::makeRequest`,
moves only) and iterate Commands by pointer instead of copying into an initializer_list (same
assertions). Guard: `release` preset + `build_release` ctest entry (label `release_build`).

Results 2026-11-29: release build clean, `ctest --preset release -LE release_build` 323/323;
`ctest --preset default` 324/324 (7 live skipped); check-core-deps and check-format OK. Reverting
the katagomo site makes `build_release` fail with the original maybe-uninitialized error.
Not done: tsan keeps its two `-Wno-error` flags (TSAN-01); whether it still needs them is unchecked.
Follow-up 2026-11-29 (owner: "make fix"): the DeadlineEngine field-wise copy now goes through a
structured binding over `command`, so a new `Command` field is a compile error there ("only 6
names provided"), checked by adding a field. New test `ext10_deadline: a kept command keeps its
args, lines and Until predicate` fails when a field is dropped (checked by dropping `args`).
Default 324/324 (`build_release` rebuilt, clean), release ext10 6/6.

## Links
`include/gomo/core/command_port.hpp`, `src/katagomo/katagomo_engine.cpp`,
`src/gomocup/gomocup_engine.cpp`
