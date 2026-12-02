# gomo-cli

`gomo-cli` is a keyboard-driven terminal tool for analysing positions with a Gomocup engine such
as Rapfi. It is the first application built on libgomo and uses only its public API. Design:
[`docs/design/gomo-cli.md`](../../docs/design/gomo-cli.md); TUI library choice:
[ADR-03](../../docs/adr/ADR-03-cli-tui-library.md).

## Build

The CMake option `GOMO_BUILD_CLI` builds it (POSIX only). The option is OFF in `CMakeLists.txt`
and ON in the `default` and `tsan` presets, so the preset build from the repository root already
makes `build/default/apps/gomo-cli/gomo-cli`:

```sh
cmake --preset default && cmake --build --preset default
```

FTXUI v7.0.3 is vendored in `third_party/ftxui`; no download is needed. To build the library
alone, configure with `-DGOMO_BUILD_CLI=OFF`. `scripts/check-cli-deps.sh` checks the gomo-cli
layer rule.

## Run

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

## Screen and keys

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

## Commands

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

## Extension files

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
- `doc <command> <text>` gives an earlier command a help line: `help <command>` prints its
  argument types and the text.
- `map <rule-or-frame> info|message|custom:<tag> [<to>=<from>...]` re-targets an earlier parse
  rule or frame once: to the Analysis panel's numbers (`info depth=d nodes=n`), to a console
  message (`message text=<field>`) or to a tag. Three tags have a fixed meaning and their own
  view: `gomo.cell` (coord, label, value) marks the label's first printable ASCII character (`!`
  when none) on an empty board cell not taken by the best move or the PV, while the report is
  for the current position, and lists the note in the Analysis panel; `gomo.status` (key, value) and
  `gomo.progress` (done, total, text) are lines there too. Their events are not listed as
  custom rows. A command waiting for `custom:<rule>` needs the new tag once the rule is mapped.
- `frame <name> open=<regex> close=<regex> [body=<regex>]` reads a block of lines as one custom
  event with the fields `open`, `lines` (the body, joined by a newline) and `close`; without
  `body=` every line inside is body. A move, `SWAP` or `ERROR` cuts a frame short and its lines
  are read one by one. Frames need the Gomocup protocol; with `--protocol gtp|katagomo` each is
  reported and ignored.
- `field <name> regex=<regex> type=<type>` goes directly after its `frame` line, before the
  `map`. Write one capture group per field. The first valid capture from the open, body or close
  lines is available to the map alongside the three text fields. Types include `score` for
  evaluations and mates, and `coords` for a space-separated list of `x,y` cells.
- `winrate scale=<number>` declares the raw value of a certain win when mapping a win rate.
- `option <name> type=<int|double|bool|string> [min=<value>] [max=<value>] [default=<value>]
  setter="command {value}"` declares a setting for libgomo's `setOption` API.
- `limit <turnTime|matchTime|maxDepth|maxNodes> option=<name>` maps a Gomocup search limit to an
  earlier integer option. Use milliseconds for times. See [the Rapfi V3 example](examples/rapfi-v3.ext).
- `fatal regex="<ECMAScript>"` marks explicit Gomocup `ERROR` lines matching the regex as fatal:
  they end the search with an error, enter `Desynced`, and refuse further searches until restart.

A bad line is skipped and reported as `file:line: text`: the first error on the status line, the
rest on stderr when the app exits. The `command`, `parse`, `doc`, `map` and `frame` lines are the
library's engine profile syntax ([`gomo/profile/loader.hpp`](../../include/gomo/profile/loader.hpp)); a parse rule
may not name a field twice. The `rule`/`layout` lines and gomo-cli's name checks are in
[`core/extension_file.hpp`](core/extension_file.hpp). A commented example for Rapfi V2 is
[`examples/rapfi.ext`](examples/rapfi.ext):

```sh
gomo-cli --engine /path/to/pbrain-rapfi --ext apps/gomo-cli/examples/rapfi.ext
```

**Rapfi and YXSHOWINFO.** Rapfi prints live depth, score and best line during a search only after
it receives `YXSHOWINFO`. gomo-cli never sends it by itself; without it the Analysis panel gets
only the closing summary. Send it with `:raw YXSHOWINFO` or the `showinfo` command of
`rapfi.ext`. On Rapfi V3 it switches to GUI mode, where unknown commands get no reply, so a later
`analyze` (YXANALZ is unknown to V3) waits until `stop`.

For Rapfi V3 detail blocks, load [`examples/rapfi-v3.ext`](examples/rapfi-v3.ext) with `--ext` and
run `:detail 2` before searching. Each `INFO PV` block produces one analysis event with a ranked
candidate, win rate and reported PV count.
