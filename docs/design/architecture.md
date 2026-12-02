---
id: CORE-05-overall-architecture
type: design
size: M
status: active
owner: codex
created: 2026-11-22
supersedes: []
links: [CORE-03-document-architecture-lifecycle, ADR-02-extensible-engine-commands, ADR-04-protocol-grammar-layer, ADR-05-engine-profile, LIVE-04-engine-destructor-closes-transport]
---
# libgomo architecture

## Intent

libgomo connects applications to Gomoku engines through a protocol-neutral `EnginePort`.
The application selects the concrete adapter and transport when it opens a session.

- [Draw.io source](architecture.drawio)
- [PNG with embedded Draw.io source](architecture.drawio.png)

## Structure

Arrows show the portable CMake link dependencies and the native libraries that extend them.
The parser links `gomo::core` for typed
tokens, line shapes and events. The profile layer compiles declarative engine extensions
into shapes, frames and command completion predicates. Gomocup supplies the protocol
guards and command encoding for those profiles. [CMakeLists.txt](../../CMakeLists.txt)

```mermaid
flowchart LR
    adapters["gomocup, gtp and katagomo"] --> parse
    adapters --> core
    adapters --> pump
    adapters -->|gomocup only| profile
    profile --> core
    profile --> parse
    parse --> core
    deadline --> core
    engine["engine (native)"] --> deadline
    transport["transport (native)"] --> pump
    process["process (POSIX)"] --> transport
```

With `GOMO_ENABLE_THREADS=OFF`, the build and installed package provide the adapters,
`gomo::core`, `gomo::parse`, `gomo::profile`, `gomo::pump` and `gomo::deadline`.
The host runs adapter calls, pump deliveries and scheduler callbacks on one thread.
It passes a `Scheduler` to `DeadlineEngine` explicitly. This configuration excludes
thread and process headers from libgomo code and has no `Threads::Threads` link dependency.

The default native configuration supplies the existing `gomo::transport` and
`gomo::engine` targets for streams, blocking searches and the default threaded scheduler,
as well as `gomo::process` on POSIX. Adapters keep their native link to `gomo::transport`
for consumers that use its stream transport transitively. The installed synchronization
header selects the same lock implementation used to compile the library.
[ADR-06](../adr/ADR-06-single-thread-pump-and-scheduler.md)

## Interfaces

```mermaid
classDiagram
direction TB

class Application {
    <<client>>
}

class EnginePort {
    <<interface>>
    +supports(Rules) bool
    +setRules(Rules) expected
    +startSearch(Position, Limits, EventSink) expected
    +stop()
    +sendRaw(line) expected
}
class EventSink {
    <<interface>>
    +onEvent(SearchEvent)
}
class SearchEvent {
    <<variant>>
    InfoEvent / BestMoveEvent / SwapEvent / PassEvent
    ResignEvent / ErrorEvent / MessageEvent / UnparsedEvent / CustomEvent
}
class CustomEvent {
    +tag string
    +fields key and Value pairs
}
class Value {
    <<variant>>
    bool, int64, double, string, Coord, Move, vectors
}
class CommandPort {
    <<interface>>
    +execute(Command, EventSink, CommandOptions) expected
    +canExecute(Command) bool
}
class Command {
    +name, lines, args, block, terminator
    +completion None, Search or Until
}
class CommandOptions {
    +force bool
}
class SearchRequest {
    +rules Rules
    +position Position
    +limits Limits
}
class RequestEncoder {
    <<function>>
    +encode(SearchRequest) expected~Lines~
}
class LineParser {
    <<function>>
    +parse(string_view) SearchEvent
}
class BoardLayout {
    +torus bool
    +blocked vector~Coord~
    +portals pairs of Coord
    +extensions map
}
class InfoEvent {
    +candidates vector~Candidate~
}
class Candidate
class Position
class Rules {
    +extensions map~string, Value~
}
class Limits
class Move
class Coord

class Transport {
    <<interface>>
    +start(TransportListener)
    +writeLine(line)
    +close()
}
class TransportListener {
    <<interface>>
    +onLine(line)
    +onClosed(CloseReason)
}
class StreamTransport
class ProcessTransport {
    +exitStatus() optional~int~
}
class ProcessOptions

class GomocupParser {
    <<functions>>
    +parseGomocupLine()
}
class GtpParser {
    <<functions>>
    +parseGtpResponseHeader()
    +parseGtpVertex()
    +formatGtpVertex()
    +parseGtpAnalyzeLine()
}

class GomocupEngine {
    +open() expected~void~
}
class GomocupFrames {
    +framer Framer
    +toEvent(frame) SearchEvent
}
class Framer
class GtpEngine {
    +open() expected~void~
}
class KataGomoEngine {
    +open() expected~void~
}
class DeadlineEngine {
    -inner_ EnginePort&
}
class BlockingSearch {
    <<function>>
    +search(EnginePort, Position, Limits) expected~SearchOutcome~
}
class SearchOutcome

Application ..> EnginePort
Application ..> BlockingSearch
BlockingSearch ..> EnginePort
BlockingSearch --> SearchOutcome

EnginePort ..> Position
EnginePort ..> Rules
EnginePort ..> Limits
EnginePort ..> EventSink
EventSink ..> SearchEvent
SearchEvent ..> InfoEvent
SearchEvent ..> CustomEvent
CustomEvent ..> Value
InfoEvent *-- Candidate
Position *-- BoardLayout
Rules ..> Value
CommandPort ..> Command
CommandPort ..> CommandOptions
Command ..> Value
RequestEncoder ..> SearchRequest
Position *-- Move
Move *-- Coord

EnginePort <|.. GomocupEngine
EnginePort <|.. GtpEngine
EnginePort <|.. KataGomoEngine
EnginePort <|.. DeadlineEngine
CommandPort <|.. GomocupEngine
CommandPort <|.. GtpEngine
CommandPort <|.. KataGomoEngine
CommandPort <|.. DeadlineEngine
GomocupEngine o--> LineParser : hook
GomocupEngine o--> RequestEncoder : hook
GomocupEngine *-- GomocupFrames
GomocupFrames *-- Framer
GtpEngine o--> LineParser : hook
GtpEngine o--> RequestEncoder : hook
KataGomoEngine o--> LineParser : hook
KataGomoEngine o--> RequestEncoder : hook
DeadlineEngine o--> EnginePort : decorates

TransportListener <|.. GomocupEngine
TransportListener <|.. GtpEngine
TransportListener <|.. KataGomoEngine
GomocupEngine --> Transport
GtpEngine --> Transport
KataGomoEngine --> Transport
Transport ..> TransportListener

GomocupEngine ..> GomocupParser
GtpEngine ..> GtpParser
KataGomoEngine ..> GtpParser

Transport <|.. StreamTransport
Transport <|.. ProcessTransport
ProcessTransport *-- ProcessOptions
```

`InfoEvent` holds search-wide summary fields (`depth`, `nodes`, `elapsed`, plus `score` and
`principalVariation` from an unranked line or the rank-1 candidate) and a `candidates` list of
`Candidate` values for per-move analysis.
[search_event.hpp](../../include/gomo/core/search_event.hpp)

### Extension points

Four additions let an application support an engine's own commands, rules and board structure
without editing the library. Each is opt-in: set none and the adapters behave as before. The
decision and the rejected options are in
[ADR-02](../adr/ADR-02-extensible-engine-commands.md).

- `CommandPort` is a second interface beside `EnginePort`, which is unchanged. `Command` is data
  with a completion: `None` (done once written), `Search` (ends at a terminal event) or
  `Until` (ends at the first event the predicate accepts). `CommandOptions::force` stops the
  running work and writes the command after its terminal event, because Rapfi drops commands sent
  while it thinks. `DeadlineEngine` forwards to the wrapped engine; `GtpEngine` supports `None`
  only. [command_port.hpp](../../include/gomo/core/command_port.hpp)
- `RequestEncoder` replaces the whole script of one `startSearch`. It is a constructor argument
  of each adapter, with the default builders public in `gomo::encode` so an application edits
  the default script instead of rewriting it. It runs under the adapter lock and must be pure.
  [search_request.hpp](../../include/gomo/core/search_request.hpp),
  [gomocup_encode.hpp](../../include/gomo/gomocup/gomocup_encode.hpp)
- `LineParser` replaces or extends how an adapter reads a line; `chainParsers` asks the
  application's parser first and falls back to the built-in one. A parser can yield
  `CustomEvent`, which is not terminal (`isTerminal`). The core keeps one terminal test for
  every adapter and decorator. [line_parser.hpp](../../include/gomo/parse/line_parser.hpp)
- `BoardLayout` (torus, blocked cells, portals) belongs to `Position`; `Rules::extensions` holds
  rules the enums lack. Both are plain data: the core checks only that cells are on the board, and
  the engine decides what it can play. The default encoders refuse them with `Unsupported`
  rather than drop them. [board_layout.hpp](../../include/gomo/core/board_layout.hpp),
  [rules.hpp](../../include/gomo/core/rules.hpp)

`Value` is the typed argument and field type used by these extension points.
`ShapeSet` tries terminal, user and built-in shapes in that order. Its fallback
`UnparsedEvent` carries the original line and typed tokens. `gomo::parse` provides the
`Framer` that holds multi-line state for an adapter. Gomocup applies profile frames before
the line parser. [Protocol grammar ADR](../adr/ADR-04-protocol-grammar-layer.md),
[Engine profile design](engine-profile.md)

## Session lifecycle

The example uses `GomocupEngine` and `ProcessTransport` on POSIX. The application owns the
transport, adapter, decorator and sink. The adapter borrows the transport, the transport
borrows the adapter as its listener, and the decorator borrows the adapter and the active
search sink. During a search, the adapter calls the relay owned by `DeadlineEngine`.
Keep the transport alive through adapter destruction and keep any sink that can still
receive an event alive through shutdown.

```mermaid
sequenceDiagram
    participant App as Application (control thread)
    participant Transport as ProcessTransport
    participant Adapter as GomocupEngine
    participant Deadline as DeadlineEngine
    participant Sink as EventSink

    App->>Transport: construct with ProcessOptions
    App->>Adapter: construct with transport
    App->>Deadline: construct with adapter
    App->>Adapter: open()
    Adapter->>Transport: start(adapter), spawn child and start reader

    Note over App,Deadline: Start the search after open() succeeds.
    App->>Deadline: startSearch(position, limits, sink)
    Deadline->>Adapter: startSearch(…, relay)
    Adapter->>Transport: writeLine() per command
    Transport->>Adapter: onLine(line) on the reader thread
    Adapter->>Deadline: onEvent(event) via relay
    Deadline->>Sink: onEvent(event)

    App->>Transport: close() from the control thread
    Transport->>Adapter: onClosed(reason) after the child is reaped
    opt Search still active at the adapter
        Adapter->>Deadline: onEvent(ErrorEvent{"engine connection closed"}) via relay
        opt Deadline has not claimed a timeout
            Deadline->>Sink: onEvent(ErrorEvent{"engine connection closed"})
        end
    end
    Transport-->>App: returns after the reader joins
    Note over App,Deadline: Destroy DeadlineEngine (cancels timers and joins running tasks), then GomocupEngine, then ProcessTransport.
```

## First consumer: gomo-cli

`gomo-cli` is a terminal analysis tool and headless batch runner for Gomocup, GTP and
KataGomo. It uses the public libgomo API and builds on POSIX with `GOMO_BUILD_CLI=ON`,
as in the `default` and `tsan` presets. FTXUI v7.0.3 is vendored for the terminal UI.
[CLI design](gomo-cli.md), [TUI library ADR](../adr/ADR-03-cli-tui-library.md),
[CLI usage](../../apps/gomo-cli/README.md)

```mermaid
flowchart LR
    exe["gomo-cli (tui/main.cpp)"] --> tui["gomo_cli_tui (tui/)"]
    exe --> wiring["gomo_cli_engine (wiring/)"]
    tui --> cli["gomo_cli_core (core/)"]
    tui --> ftxui["FTXUI"]
    wiring --> cli
    wiring --> libs["gomocup, gtp, katagomo, engine, process, parse"]
    cli --> core
    cli --> profile
    cli --> threads["Threads::Threads"]
```

| Target | Holds | May depend on |
|---|---|---|
| `gomo_cli_core` | game model, command parser, session, event queue, view models, batch runner | `gomo::core`, `gomo::profile`, `Threads::Threads` and the `CloseReason` declaration from transport |
| `gomo_cli_engine` | `RawLogTransport`, engine stacks, protocol commands and profile wiring | the CLI core and libgomo adapters, engine, process and parse |
| `gomo_cli_tui` | panels and key handling over the view-models | the CLI core and FTXUI |
| `gomo-cli` (exe) | `main.cpp`: flags, wiring, FTXUI loop | all of the above |

`scripts/check-cli-deps.sh` (ctest `cli01_deps`) checks the layer boundaries. The CLI core and
wiring include no FTXUI header. The CLI core includes no protocol adapter, process, wiring
or TUI header. The TUI depends on the wiring only in `main.cpp`, and the library depends
on no app code.

**Engine stack.** The wiring composes `ProcessTransport`, `RawLogTransport`, the selected
adapter and `DeadlineEngine`. `RawLogTransport` records every `>>` and `<<` line.
The CLI core talks to `DeadlineEngine` through `EnginePort` and `CommandPort`, and obtains
protocol-specific commands through `ProtocolCommands`. Teardown closes the transport before
destroying the decorator and adapter. [Engine stack](../../apps/gomo-cli/wiring/engine_stack.hpp)

**Threads.** The engine's reader thread and `ThreadScheduler` tasks only push items
(engine events, raw lines, close notices) onto the CLI core's `EventQueue` and call a
non-blocking `wake()` after releasing the queue mutex. The UI or batch thread owns the
`Session` and the game, makes port calls, and drains the queue. Each item carries a generation
number so the session can discard items from a previous engine after restart.
[event_queue.hpp](../../apps/gomo-cli/core/event_queue.hpp)

## Trade-offs

Each adapter closes its borrowed transport in its destructor after a successful `open()`.
For a standalone adapter, this lets scope exit end active work while the adapter and sink
are still alive. Closing may invoke sink callbacks and join the reader, so destroy the
adapter on the control thread with callback locks released.
[Shutdown decision](../audit/AUD-13-engine-destructor-closes-transport.md)

With `DeadlineEngine`, the application explicitly closes the transport before destroying
the decorator, because the adapter can still call the decorator's relay during close.
`GomocupEngine::onClosed()` can deliver `ErrorEvent{"engine connection closed"}` to the
active sink. If the deadline already expired, the relay consumes the
adapter's terminal event. [GomocupEngine source](../../src/gomocup/gomocup_engine.cpp#L178),
[DeadlineEngine source](../../src/engine/deadline_engine.cpp#L78)

The sink can be released once its terminal callback returns, including a timeout callback
from the scheduler. [ProcessTransport](../../include/gomo/process/process_transport.hpp),
[GomocupEngine](../../include/gomo/gomocup/gomocup_engine.hpp),
[DeadlineEngine](../../include/gomo/engine/deadline_engine.hpp)
