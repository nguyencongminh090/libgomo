---
id: CORE-11-refactor-developer-guide
type: todo
size: M
status: active
owner: codex
created: 2026-12-01
supersedes: []
links: [DIST-01-cmake-install-export, DIST-02-examples, EP-08-engine-profile-design]
planning: 
---
# Refactor the libgomo Developer and Contributor Guide

## Scope

Refactor `docs/guide/developer-guide.tex` in English and regenerate the accompanying PDF. Use
consistent C++ and CMake terminology and write for developers integrating or contributing to
libgomo. Give readers a clear path from the project overview to a first search, build and
integration tasks, architecture and API reference, and contributor guidance.

- Explain how an application request flows through `EnginePort`, a protocol adapter and a
  transport, and how engine output becomes typed events. Cover protocol selection, extension
  points, and the ownership and callback rules an integrator needs. Align the module overview
  with the current CMake targets, including `gomo::profile`.
- Document requirements, supported platforms, build presets (`default`, `release`, `tsan`),
  and the steps to build, test and install the library. Show how a consumer uses a source
  checkout with `add_subdirectory` or an installed package with
  `find_package(libgomo CONFIG REQUIRED)` and the corresponding `gomo::` targets.
- Anchor the getting-started tutorial in the checked-in examples. Give commands and expected
  results that readers can reproduce with the repository's test engine. Explain what the
  examples demonstrate about blocking search, asynchronous stop, custom parsing and deadlines.
  Link to the CLI and engine profile guides for details and explain the profile integration
  path, including command completion, at the level needed by a library consumer.

## Don't

Keep the work within the developer guide and its generated PDF. Use public, generic examples.
Exclude private paths, private binaries and versions, machine-specific output, local incident
history, and engine-specific edge cases. Document public protocol and platform constraints
where they affect integration.

## Documentation references

- Use parallel CMake snippets for installed and embedded dependencies with the same namespaced
  target. [{fmt} Get Started](https://fmt.dev/latest/get-started/)
- Give readers separate entry points for build and linking guidance, annotated examples, and
  API reference. [libgit2 Learning Center](https://libgit2.org/docs/)
- Explain how an install tree supplies imported targets and usage requirements. Demonstrate
  package consumption from a separate project.
  [CMake Importing and Exporting Guide](https://cmake.org/cmake/help/latest/guide/importing-exporting/index.html)

## Done-when

Proposed acceptance checks for owner review before registration in `docs/features.json`:

- Follow the published build, install and consumer steps from clean build directories. Confirm
  both CMake integration paths link and run the documented consumer example.
- Run the smoke, example and installed-package tests with the command below. Confirm the
  example descriptions and expected results match.
- Review the architecture and lifecycle explanations against `CMakeLists.txt`, `include/gomo/`,
  and the design docs. Review the guide for a clear reading order, consistent English and
  technical terminology, working references, and the absence of private details.
- Build the PDF out of tree with `latexmk -pdf`, inspect its contents and layout, and verify
  that the checked-in PDF comes from the revised source.

```sh
ctest --preset default -R '^(smoke|example_|dist01_install_consumer$)' --no-tests=error --output-on-failure
```

## Evidence

- Built a clean POSIX checkout with `cmake --preset default` and
  `cmake --build --preset default --parallel 5`. Ran the four checked-in examples with the
  documented fake engine arguments. The depths, moves, custom event and timeout matched the
  guide, including the normal result from the deadline example.
- Installed with `cmake --install build/default --prefix "$prefix"`. Copied
  `examples/search.cpp` to a standalone consumer project and used each CMake listing from the
  guide in a fresh build directory. The installed and embedded executables both printed
  `depth 1` and `best move 9,7`.
- The Done-when CTest filter passed all six tests in the clean checkout.
- The workspace's full `ctest --preset default --parallel 5` run passed 351 tests, including
  the Release build check. Seven optional real-engine tests skipped.
- Reviewed the protocol and lifecycle descriptions against the public headers, implementations
  and design documents. Checked the direct public links against the root CMake file. An
  installed-package probe loaded the published profile, compiled its line rules and frames,
  preserved the terminal move and encoded `INSPECT 7,7`. The completion predicate accepted
  the mapped custom event, terminal move and configured error reply.
- Rebuilt the 23-page PDF with `latexmk -pdf -halt-on-error -interaction=nonstopmode` and an
  out-of-tree output directory. Reviewed the rendered pages and diagrams, extracted text and
  checked the relative links against their files. The final log had no undefined references,
  LaTeX warnings or overfull boxes. The checked-in PDF matches the build byte for byte.
- Guide and PDF committed as `a04fc7c`. Acceptance registration awaits explicit owner approval.

## Links

- [Developer guide source](../guide/developer-guide.tex)
- [Runnable examples](../../examples/README.md)
- [Architecture overview](../design/architecture.md)
- [Engine profile design](../design/engine-profile.md)
- [gomo-cli guide](../../apps/gomo-cli/README.md)
