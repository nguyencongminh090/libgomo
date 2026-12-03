# Locates Emscripten's CMake toolchain file for the `wasm` preset.
# Resolution order: EMSDK env var, emcc on PATH, common local SDK installs.
set(_gomo_emscripten_toolchain "")

if(DEFINED ENV{EMSDK} AND EXISTS "$ENV{EMSDK}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake")
  set(_gomo_emscripten_toolchain "$ENV{EMSDK}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake")
endif()

if(NOT _gomo_emscripten_toolchain)
  find_program(_gomo_emcc NAMES emcc)
  if(_gomo_emcc)
    get_filename_component(_gomo_emcc_real "${_gomo_emcc}" REALPATH)
    get_filename_component(_gomo_emcc_dir "${_gomo_emcc_real}" DIRECTORY)
    if(EXISTS "${_gomo_emcc_dir}/cmake/Modules/Platform/Emscripten.cmake")
      set(_gomo_emscripten_toolchain "${_gomo_emcc_dir}/cmake/Modules/Platform/Emscripten.cmake")
    endif()
  endif()
endif()

if(NOT _gomo_emscripten_toolchain)
  foreach(_gomo_candidate
      "$ENV{HOME}/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
      "/opt/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
      "/usr/share/emscripten/cmake/Modules/Platform/Emscripten.cmake")
    if(EXISTS "${_gomo_candidate}")
      set(_gomo_emscripten_toolchain "${_gomo_candidate}")
      break()
    endif()
  endforeach()
endif()

if(NOT _gomo_emscripten_toolchain)
  message(FATAL_ERROR
    "Emscripten toolchain not found. Source emsdk_env.sh or set EMSDK before running `cmake --preset wasm`.")
endif()

include("${_gomo_emscripten_toolchain}")
