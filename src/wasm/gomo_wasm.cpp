// WebAssembly module entry anchor for gomo.wasm (ADR-12).
// All exported symbols come from gomo::c (include/gomo/c/gomo.h); this file keeps the link target
// non-empty under CMake when building with Emscripten (--no-entry).
#include "gomo/c/gomo.h"
