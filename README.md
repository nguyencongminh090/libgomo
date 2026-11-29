# libgomo

libgomo is a C++23 library for connecting applications to Gomoku engines. Applications use
`EnginePort` to start searches. Protocol adapters translate requests into engine commands and
parse replies into typed events such as search progress and best moves.

libgomo provides adapters for Gomocup (Piskvork), GTP with KataGomo's Gomoku extensions, and
KataGomo's `gom` mode. For an interactive or batch terminal application built on the library,
see the [gomo-cli guide](apps/gomo-cli/README.md).

## Run your first search

This example requires a POSIX system, CMake 3.25 or later, Ninja, a C++23 compiler, a libgomo
checkout and a Gomocup-compatible engine executable. Create a directory for the example.
Save the following as `CMakeLists.txt` and replace `/path/to/libgomo` with the checkout path.

```cmake
cmake_minimum_required(VERSION 3.25)
project(first_search LANGUAGES CXX)
add_subdirectory("/path/to/libgomo" gomo)
add_executable(first_search main.cpp)
target_link_libraries(first_search PRIVATE gomo::gomocup gomo::process gomo::engine)
```

Save the program in `main.cpp`.

```cpp
#include <chrono>
#include <iostream>
#include <variant>

#include "gomo/engine/blocking_search.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/process/process_transport.hpp"

int main(int argc, char** argv) {
    using namespace gomo;
    using namespace std::chrono_literals;

    if (argc != 2) {
        std::cerr << "usage: first_search /path/to/gomocup-engine\n";
        return 2;
    }

    auto position = Position::create(15, 15);
    if (!position || !position->play({7, 7}) || !position->play({8, 7})) {
        std::cerr << "could not set up the position\n";
        return 1;
    }

    ProcessTransport transport{ProcessOptions{.program = argv[1]}};
    GomocupEngine engine{transport};
    DeadlineEngine bounded{engine};
    if (!engine.open()) {
        transport.close();
        std::cerr << "could not open the engine\n";
        return 1;
    }

    auto outcome = search(bounded, *position, Limits{.turnTime = 2000ms});
    transport.close();  // Joins the reader thread while the adapter and decorator are alive.
    if (!outcome) {
        std::cerr << "could not start the search\n";
        return 1;
    }
    if (const auto* best = std::get_if<BestMoveEvent>(&outcome->terminal)) {
        std::cout << "best move: " << best->coord.x << ',' << best->coord.y << '\n';
        return 0;
    }
    if (const auto* error = std::get_if<ErrorEvent>(&outcome->terminal)) {
        std::cerr << "engine error: " << error->message << '\n';
    } else {
        std::cerr << "search ended without a move\n";
    }
    return 1;
}
```

From the example directory, build the program and replace `/path/to/gomocup-engine` with the path
to your engine executable.
The program asks the engine to search a 15×15 board with two stones already played. It prints
the best move as a zero-based `x,y` coordinate.

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/first_search "/path/to/gomocup-engine"
```

## Library components

| CMake target | Role |
|---|---|
| `gomo::core` | Protocol-neutral types and interfaces, including `Position`, `Rules`, `Limits`, `SearchEvent` and `EnginePort`. |
| `gomo::parse` | Parsers that turn Gomocup and GTP output into typed events. |
| `gomo::transport` | Line-oriented transport interface and `StreamTransport` for existing streams. |
| `gomo::process` | `ProcessTransport` runs the engine as a child process on POSIX. |
| `gomo::gomocup` | Gomocup adapter with support for Yixin protocol extensions. |
| `gomo::gtp` | GTP adapter with KataGomo's Gomoku extensions. |
| `gomo::katagomo` | Adapter for KataGomo's `gom` mode. |
| `gomo::engine` | Blocking `search()` helper and `DeadlineEngine`, which enforces search deadlines. |

For a non-blocking search, pass an `EventSink` to `EnginePort::startSearch` and keep the sink alive
until the terminal callback returns. The adapter delivers progress (`InfoEvent`) on its reader
thread. A terminal event reports a best move, swap, pass, resignation or error. `DeadlineEngine`
can deliver timeout errors from its watchdog thread.

See the [architecture overview](docs/design/architecture.md) and
[developer guide](docs/guide/developer-guide.pdf) for component dependencies and lifecycle details.

## Extend libgomo

- Supply a `parse::LineParser` to recognise engine-specific output and emit a typed event,
  including `CustomEvent`. For Gomocup, use `parse::chainParsers(custom, parse::parseGomocupLine)`
  to keep the built-in parser as a fallback.
- Supply a `gomo::RequestEncoder` to control how an adapter encodes a search request.
- Use `CommandPort` to send engine-specific commands. Completion modes vary by adapter.
  See the [engine command design](docs/adr/ADR-02-extensible-engine-commands.md).
- Implement `EnginePort` and optionally `CommandPort` to support another protocol.

## Build and test

From the repository root, use CMake 3.25 or later, Ninja and a C++23 compiler. The project has been
tested with GCC 15 and includes its own copy of doctest.

```sh
cmake --preset default
cmake --build --preset default
ctest --preset default
```

The `default` preset enables warnings as errors in Debug builds and builds `gomo-cli` on POSIX.
Run `ctest --preset default -R smoke` for a quick check. For ThreadSanitizer, use `tsan` in place
of `default` in all three commands.

Live integration tests are optional. Each test skips when the environment variable for its engine
executable is unset. See the [live test configuration](tests/CMakeLists.txt#L111) for the settings.

## Changelog

### Unreleased

- Renamed the C++ namespace, public header paths and CMake target namespace from `pygomo` to `gomo`.
  See the [migration notes](docs/audit/AUD-09-libgomo-migration.md).
- Added Gomocup, GTP and KataGomo protocol selection and headless batch mode with JSON Lines output
  in `gomo-cli` v2. See the [CLI guide](apps/gomo-cli/README.md).
- Improved the `gomo-cli` terminal interface with a responsive layout, command completion and
  in-app help.

## Contributing

We welcome documentation fixes, code contributions and reports from people using libgomo with
Gomoku engines. Sample engine output and test fixtures help broaden protocol coverage.

- Open an issue with the engine name and version, steps to reproduce and any relevant engine output.
- Open a pull request with a short description of the change and how you verified it. See the
  [build and test instructions](#build-and-test), [project commands](CLAUDE.md) and
  [developer guide](docs/guide/developer-guide.pdf). The [documentation map](docs/README.md)
  explains where project records live.

## Project status

libgomo is at version 0.1.0. The Gomocup adapter has been tested with a real engine. Testing for
the GTP and KataGomo `gom` adapters currently uses simulated engine responses. When an application
calls `stop()`, those adapters let the search run to completion. See the
[GTP stop investigation](docs/audit/AUD-02-gtp-stop-spike.md).

## Migrating from PyGomo

Update the names in your application and CI configuration, then rebuild libgomo and the
application from source. Configure with a fresh build directory to replace cached settings
and archive paths.

| Surface | Before | After |
|---|---|---|
| CMake project | `PyGomo` | `libgomo` |
| Headers | `#include <pygomo/core/position.hpp>` | `#include <gomo/core/position.hpp>` |
| Namespaces | `pygomo`, `pygomo::parse`, `pygomo::encode` | `gomo`, `gomo::parse`, `gomo::encode` |
| CMake aliases | `pygomo::{core,transport,parse,engine,gomocup,gtp,katagomo,process}` | `gomo::` with the same components |
| CMake targets and archives | `pygomo_<component>`, `libpygomo_<component>.a` | `gomo_<component>`, `libgomo_<component>.a` |
| Build option and helper | `PYGOMO_WARNINGS_AS_ERRORS`, `pygomo_enable_warnings` | `GOMO_WARNINGS_AS_ERRORS`, `gomo_enable_warnings` |
| Test targets | `pygomo_*_tests`, `pygomo_smoke` | `gomo_*_tests`, `gomo_smoke` |
| Fixture definitions | `PYGOMO_FIXTURE_DIR`, `PYGOMO_GTP_FIXTURE_DIR` | `GOMO_FIXTURE_DIR`, `GOMO_GTP_FIXTURE_DIR` |
| Live test environment variables | `PYGOMO_` prefix | `GOMO_` prefix with the same suffixes |

[Migration decision](docs/audit/AUD-09-libgomo-migration.md)
