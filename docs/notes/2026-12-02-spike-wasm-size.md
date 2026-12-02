---
id: 2026-12-02-spike-wasm-size
type: note
size: S
status: active
owner: claude
created: 2026-12-02
supersedes: []
links: [language-bindings]
---
# SPIKE: libgomo .wasm size under Emscripten
Temporary scratch for an S-size task. Spike: throwaway code (kept outside the repo), only the
measurements are recorded here. Planning `language-bindings` asked for this number.

## What
Build the library sources with Emscripten (emsdk 6.0.10, C++23, `-flto`, no pthreads) and measure
the `.wasm`. Three tiny programs, each linking real repo sources and run under node:
- A: `gomo_core` + `gomo_parse`, calls `parseGomocupLine`.
- C: A plus `GomocupEngine` and `gomocup_encode` over a fake `Transport` (BOARD block written,
  info and best-move lines parsed).
- B: C plus `gomo_profile` and `gomocup_profile`.
Transport, process and engine (`DeadlineEngine`) targets were left out: they need threads.

## Outcome
| Program | `-Oz` raw | `-Oz` gzip -9 | `-O2` raw |
|---|---|---|---|
| A parse only | 85.8 KB | 41.7 KB | 87.2 KB |
| C + Gomocup adapter | 350.6 KB | 159.7 KB | not built |
| B + profile | 350.6 KB | 159.7 KB | 442.1 KB (gzip 187.4 KB) |

- C++23 with `std::expected`, `std::variant`, `std::function` compiles and runs with Emscripten
  6.0.10; the planning's open risk is gone for this compiler. `gomo_core` and `gomo_parse` need
  no thread support.
- The adapter adds about 265 KB raw. The profile layer adds nothing measurable (LTO drops it when
  unused). I did not find what makes the adapter large; `<sstream>`/`<fstream>`/`<iostream>`
  appear in `gomocup_profile.cpp`, `frames.cpp`, `shapes.cpp` and `loader.cpp`, not in the
  adapter, so a guess would be wrong. Profile with a symbol-size tool before optimising.
- `-fno-exceptions` builds core+parse (87.4 KB) but not the profile layer: `try` appears in
  `gomocup_profile.cpp`, `profile/frames.cpp`, `profile/shapes.cpp`, `profile/loader.cpp`.
- Not measured: brotli (tool absent), a C API and JSON layer (not written), and the timer-based
  deadline. Add the JSON serializer to the budget: it is not in these numbers.
- Reference point for the budget: the library is roughly 0.35 MB raw, 0.16 MB gzip with the
  Gomocup adapter, before the C API and JSON.
