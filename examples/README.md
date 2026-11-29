# libgomo examples

Short programs that drive a Gomocup engine through libgomo. The explanations are in the
developer guide (`docs/guide/developer-guide.tex`); each file names the section it belongs to.

| Program | Shows | Guide section |
|---|---|---|
| `search.cpp` | one blocking search with `ProcessTransport` and `GomocupEngine` | A blocking search with a deadline |
| `stop.cpp` | an asynchronous search with an `EventSink`, ended by `stop()` | An asynchronous search with a custom sink; The engine port |
| `custom_parser.cpp` | an extra output line read into a `CustomEvent` with `parse::chainParsers` | Write your own commands, rules and board layouts, step 1 |
| `deadline.cpp` | a search deadline from `DeadlineEngine` | Why deadlines live in a decorator |

Every program takes the engine and its arguments: `gomo_example_search <engine> [args...]`.
They need `gomo::process`, so they build on POSIX only.

## Build and run

```sh
cmake --preset default            # GOMO_BUILD_EXAMPLES is on in the presets, off otherwise
cmake --build --preset default
ctest --preset default -R '^example_'   # runs them against the fake engine, not a real one
./build/default/examples/gomo_example_search /path/to/pbrain-engine
```

Elsewhere, configure with `-DGOMO_BUILD_EXAMPLES=ON`.
