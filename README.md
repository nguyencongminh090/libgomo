# libgomo

A C++23 layer between an application and Gomoku engines. The application talks to one interface,
`EnginePort`; adapters turn that into each engine's text protocol and parse the engine's output
back into typed events.

Goals: low coupling, several protocols behind one interface, open extension points (custom
parsers, encoders and commands), and clean parsing of engine output.

## Layers

```text
 application
     |  EnginePort / CommandPort
 DeadlineEngine, blocking search()      <- optional helpers (gomo::engine)
     |
 GomocupEngine | GtpEngine | KataGomoEngine   <- protocol adapters
     |            parsers (gomo::parse)
 Transport  (ProcessTransport, StreamTransport)
     |
 engine process
```

| Library | Role |
|---|---|
| `gomo::core` | Protocol-neutral types: `Position`, `Rules`, `Limits`, `SearchEvent`, `EnginePort`. No I/O, thread, process or protocol header (`scripts/check-core-deps.sh`). |
| `gomo::parse` | Pure text-to-event parsers for Gomocup and GTP lines. |
| `gomo::transport` | Line-oriented channel to an engine. |
| `gomo::process` | `ProcessTransport`: spawns the engine as a child process (POSIX). |
| `gomo::gomocup` | Adapter for Gomocup / Piskvork engines with the Yixin extensions (e.g. Rapfi). |
| `gomo::gtp` | Adapter for GTP engines with the KataGomo Gomoku extensions. |
| `gomo::katagomo` | Adapter for KataGomo's `gom` mode. Written from the source; not yet run against a real engine. |
| `gomo::engine` | `search()` (blocking) and `DeadlineEngine` (adds a time limit to any engine). |

Details: [`docs/design/architecture.md`](docs/design/architecture.md) and the developer guide
(`docs/guide/developer-guide.pdf`).

## Example

On POSIX, add the libgomo checkout to your CMake project. Save this as `CMakeLists.txt`
and replace `/path/to/libgomo` with the checkout path.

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
    if (!position || !position->play({7, 7}) || !position->play({8, 7})) return 1;

    ProcessTransport transport{ProcessOptions{.program = argv[1]}};
    GomocupEngine engine{transport};
    if (!engine.open()) return 1;
    DeadlineEngine bounded{engine};
    auto outcome = search(bounded, *position, Limits{.turnTime = 2000ms});
    transport.close();  // Joins the reader thread while the adapter and decorator are alive.
    if (!outcome) return 1;
    if (const auto* best = std::get_if<BestMoveEvent>(&outcome->terminal)) {
        std::cout << "best move: " << best->coord.x << ',' << best->coord.y << '\n';
        return 0;
    }
    if (const auto* error = std::get_if<ErrorEvent>(&outcome->terminal)) {
        std::cerr << "engine error: " << error->message << '\n';
    }
    return 1;
}
```

Build the example and pass the path to a Gomocup engine such as Rapfi. The program prints
the engine's move as a zero-based `x,y` coordinate.

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/first_search /path/to/pbrain-rapfi
```

For a non-blocking search, pass your own `EventSink` to `EnginePort::startSearch`.
Progress (`InfoEvent`) arrives on the adapter's reader thread. A terminal event reports
a best move, swap, pass, resignation, or error.

## Extending

- **Another output format:** pass a `parse::LineParser` to an adapter, or chain it with the default
  using `chainParsers(custom, parseGomocupLine)`. Unknown output can be returned as `CustomEvent`.
- **Another request shape:** pass a `RequestEncoder` to build the protocol lines of each search.
- **Engine-specific commands:** `CommandPort` (implemented by every adapter) sends a command and,
  if wanted, waits for a terminal event. See `docs/adr/ADR-02-extensible-engine-commands.md`.
- **Another protocol:** implement `EnginePort` (and optionally `CommandPort`) over any `Transport`.

## Build and test

Requires CMake >= 3.25, Ninja and a C++23 compiler (checked with g++ 15). Tests use doctest,
vendored in `third_party/`.

```sh
cmake --preset default && cmake --build --preset default   # Debug, warnings are errors
ctest --preset default                                     # all tests
ctest --preset default -R smoke                            # quick check
cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan   # ThreadSanitizer
```

Set `GOMO_RAPFI` to a Rapfi executable for the general live tests. Set `GOMO_RAPFI_V2`
and `GOMO_RAPFI_V3` to the corresponding executables for the version-specific force tests.
The rectangular-board test also uses `GOMO_RAPFI_V3`. Each live test skips when its
required executable setting is unset.

Checks: `scripts/check-core-deps.sh` (core dependency rule), `scripts/check-cli-deps.sh`
(gomo-cli layer rule), `scripts/check-format.sh` (clang-format 21.1.8),
`node scripts/harness/harness-check.mjs` (docs lint).

## gomo-cli

`gomo-cli` is a keyboard-driven terminal tool for analysing positions with a Gomocup engine such
as Rapfi. It is the first application built on libgomo and uses only its public API. Design:
[`docs/design/gomo-cli.md`](docs/design/gomo-cli.md); TUI library choice:
[ADR-03](docs/adr/ADR-03-cli-tui-library.md).

### Build

The CMake option `GOMO_BUILD_CLI` builds it (POSIX only). The option is OFF in `CMakeLists.txt`
and ON in the `default` and `tsan` presets, so the preset build above already makes
`build/default/apps/gomo-cli/gomo-cli`. FTXUI v7.0.3 is vendored in `third_party/ftxui`; no
download is needed. To build the library alone, configure with `-DGOMO_BUILD_CLI=OFF`.

### Run

```sh
gomo-cli -e|--engine <path> [-p|--protocol gomocup|gtp|katagomo] [--arg <word>]...
         [--cwd <dir>] [--stderr] [-b|--board WxH]
         [-r|--rule "<freestyle|standard|renju> [opening ...] [maxmoves N]"]
         [-t|--time <ms>] [--grace <ms>] [--ext <file>]... [--load <file>]
         [--ascii] [--batch | --script <file>] [--json]
gomo-cli -h|--help | -v|--version
```

| Flag | Meaning |
|---|---|
| `-e, --engine <path>` | The engine executable. Required. A relative path with `/` is resolved from the current directory. |
| `-p, --protocol <name>` | Protocol adapter: `gomocup` (default), `gtp`, or `katagomo`. |
| `--arg <word>` | One argument for the engine; repeat it for more. The value may start with `-`. |
| `--cwd <dir>` | The engine's working directory. Default: the directory of `--engine` (a bare name found in `PATH` inherits the current one). |
| `--stderr` | Show the engine's stderr in the console too. |
| `-b, --board WxH` | Board size, default `15x15`. |
| `-r, --rule "..."` | Start rule, same words as the `rule` command, e.g. `-r "renju opening swap2"`. |
| `-t, --time <ms>` | Time per move for `go`, default `5000ms`. `0` means no limit. |
| `--grace <ms>` | Extra time before `DeadlineEngine` reports a silent engine; default: the library's. |
| `--ext <file>` | An extension file (see below); repeat it for more. |
| `--load <file>` | Replay a saved game script into the initial position before starting. |
| `--ascii` | Render the board with ASCII glyphs (`X`/`O`/`.`) instead of Unicode (`●`/`○`/`·`/hoshi). |
| `--batch` | Run headlessly without FTXUI, reading commands from stdin. |
| `--script <file>` | Run headlessly without FTXUI, reading commands from `<file>`. |
| `--json` | Emit JSONL output (one JSON object per line; requires `--batch` or `--script`). |

Each long flag also takes the form `--flag=value`. A bad flag prints the error and the usage text
and exits with status 2.

```sh
build/default/apps/gomo-cli/gomo-cli -e /path/to/pbrain-rapfi -t 3000
printf 'play h8\ngo\nquit\n' | build/default/apps/gomo-cli/gomo-cli -e /path/to/pbrain-rapfi --batch --json
```

### Screen and keys

The screen shows the board (left, Unicode `●`/`○` with hoshi on 15x15 and 19x19 by default, or
ASCII with `--ascii`), the move list, the engine console (top right), the Analysis panel (under the
console), a color-coded status bar (engine name and state badge, rules, side to move, last error),
and a dedicated key-hints footer line. Narrow terminals automatically switch to a stacked vertical
layout. The board marks the last move as `[●]`/`[X]`, the engine's best move as `*` and the best
line as numbers.

| Where | Key | Action |
|---|---|---|
| anywhere | `:` | open the command line |
| | `?` | toggle the in-app help overlay (`Esc`/`?`/`q` closes it) |
| | `q`, Ctrl-C | quit (closes the engine first) |
| | Tab, Shift-Tab | focus board, move list, console, analysis in turn |
| | `a` | focus the Analysis panel directly |
| | `m` / `c` | show or hide the MoveList / Console panel |
| | `u` / `r` | undo / redo |
| | `g` / `s` | `go` / `stop` |
| board | arrows, `h` `j` `k` `l` | move the cursor |
| | Enter / click | play at the cursor (click moves cursor, second click plays) |
| | `p` | play the best move the last search showed |
| move list | arrows, `j` `k`, Home, End, click | select a ply |
| | Enter | jump the board to that ply |
| console | `1`-`8` | show or hide a line kind: sent, info, best move, message, error, unparsed, custom, closed |
| | Space / End | pause / follow new lines |
| | arrows, `j` `k`, PgUp, PgDn | scroll (1 or 10 rows) |
| Analysis | arrows, `j` `k`, Home, End, click | select a row; its line shows on the board while focused |
| | Enter | play the selected candidate move (when report matches position) |
| command line | Enter / Esc | run / cancel (Backspace on an empty line also closes it) |
| | Left / Right / Home / End | move the UTF-8 editing cursor |
| | Backspace / Delete / Ctrl-W / Ctrl-U | delete char / forward char / previous word / whole line |
| | Tab | complete command names, subcommands, and flags (`--force`, `--until`) |
| | Up / Down | history |

`go` shows the best move but does not play it; `play best` or `p` plays it. At start and after
`engine restart` the app sends `ABOUT` (on Gomocup) to learn the engine name; `go` is refused as
busy until the reply arrives.

The Analysis panel shows depth, nodes, nps, time, color-coded score and the best line, and a
multi-PV table (rank, move, score, plus `visits`, `win`, `draw` auto-hidden when empty, and PV).

### Commands

Type `:` and a command; Enter runs it. A parse error stays on the line with a caret under the bad
word, and nothing is sent. Short aliases: `p` (`play`), `n` (`new`), `q` (`quit`), `a` (`analyze`),
`u` (`undo`), `r` (`redo`).

| Command | Effect |
|---|---|
| `play <coord>`, `play best` (`p`) | Place a stone for the side to move; or play the shown best move. |
| `undo` (`u`), `redo` (`r`) | Take back or replay one move. |
| `new [w h]` (`n`) | Empty board; keeps the rules and layout, and the size unless given. |
| `go [time=ms] [depth=n] [nodes=n] [match=ms]` | Search the position. No `time=` uses `--time`; `time=0` and `match=0` mean no limit. |
| `analyze <coord>...` (`a`) | Analyse exactly these cells (Yixin `YXANALZ`). At least one cell. |
| `stop` | Stop the running search or command. |
| `rule <freestyle\|standard\|renju> [opening free\|swap1\|swap2] [maxmoves N]` | Set the rules (validated inline against protocol capabilities). |
| `layout block <coord>` | Block or unblock a cell. |
| `layout torus on\|off` | Wrap the board edges or not. |
| `layout portal <a> <b>` | Link two cells, or unlink them. |
| `ext rule <key> <value>`, `ext layout <key> <value>`, `ext clear` | Set or clear rule and layout extension entries. |
| `cmd <NAME> [args...] [--until <token>] [--force]` | Send an engine command; `--until` waits until a reply line starts with the token or a custom event's tag equals it; a move or an `ERROR` reply also ends the wait. `--force` stops the running work first. |
| `raw <line>` | Send one line to the engine as is. |
| `engine restart` | Start a new engine process. |
| `save <file>`, `load <file>` | Save or load the game as a command script. |
| `help [command]` | Open the in-app help overlay (optionally showing usage for `command`). |
| `quit` (`q`) | Quit. |

Commands from `--ext` files are added to the list and to Tab completion; each takes
`[--force]`.

**Coordinates.** `h8`: column letters, then the row. Letters include `i`; after `z` come `aa`,
`ab`, and so on. Row 1 is the bottom row, so `h8` is the centre of a 15x15 board. `x,y`: zero-based,
with `0,0` the top-left cell (the library's `Coord`). `7,7` is also the centre of 15x15.

**Save and load.** `save` writes a script of commands: a `# gomo-cli game script` header, `new`,
`rule`, the `layout` and `ext` lines, one `play` per move, and one `undo` per move past the
shown ply. `load` replays such a script on a fresh game and accepts only `play`, `undo`, `redo`,
`new`, `rule`, `layout` and `ext` lines. Time limits are not saved.

### Extension files

`--ext <file>` adds an engine's own commands, output parsers and rule keys without rebuilding.
One definition per line; `#` starts a comment.

```text
command hashusage name=YXSHOWHASHUSAGE until=custom:hashusage|error
parse hashusage regex="^MESSAGE Transposition table full: ([0-9.]+)%$" fields=percent:double
command nbest name=YXNBEST args=int setup=position until=terminal|error
rule caution_factor=1
```

- `command <cli-name> name=<head>` adds a command; options: `args=<type>,...` (int, double,
  bool, coord, coords, string), `setup=position`, `block=position`, `terminator=<line>`,
  `until=none|terminal|error|custom:<tag>|token:<text>` (alternatives joined by `|`) and
  `force=yes|no` (`yes` always stops the running work first; with `no`, a typed `--force` still
  does).
- `parse <tag> regex=<ECMAScript> fields=<name>:<type>,...` turns a matching engine line into a
  custom event (shown in the console). It is tried before the built-in Gomocup parser.
- `rule <key>=<value>` and `layout <key>=<value>` set extension entries; the Gomocup encoder
  sends each as `INFO <key> <value>` before a search.

A bad line is skipped and reported as `file:line: text`: the first error on the status line, the
rest on stderr when the app exits. The full format is in
`apps/gomo-cli/core/extension_file.hpp`. A commented example for Rapfi V2 is
[`apps/gomo-cli/examples/rapfi.ext`](apps/gomo-cli/examples/rapfi.ext):

```sh
gomo-cli --engine /path/to/pbrain-rapfi --ext apps/gomo-cli/examples/rapfi.ext
```

**Rapfi and YXSHOWINFO.** Rapfi prints live depth, score and best line during a search only after
it receives `YXSHOWINFO`. gomo-cli never sends it by itself; without it the Analysis panel gets
only the closing summary. Send it with `:raw YXSHOWINFO` or the `showinfo` command of
`rapfi.ext`. On Rapfi V3 it switches to GUI mode, where unknown commands get no reply, so a later
`analyze` (YXANALZ is unknown to V3) waits until `stop`.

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
| Live test settings | `PYGOMO_RAPFI`, `PYGOMO_RAPFI_V2`, `PYGOMO_RAPFI_V3` | `GOMO_RAPFI`, `GOMO_RAPFI_V2`, `GOMO_RAPFI_V3` |

[Migration decision](docs/audit/AUD-09-libgomo-migration.md)

## Project status

Version 0.1.0. Known limits are listed in [`docs/handoff.md`](docs/handoff.md): GTP and KataGomo
engines cannot interrupt a search, and Rapfi V3 may drop a command written right after its move
(`docs/audit/AUD-08`).

Process and layout of `docs/`: see [`docs/README.md`](docs/README.md) and `CLAUDE.md`.
