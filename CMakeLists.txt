cmake_minimum_required(VERSION 3.25)
project(libgomo VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GOMO_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(GOMO_ENABLE_THREADS "Build native synchronization and thread-dependent libraries" ON)
option(BUILD_TESTING "Build the native test suite" ON)
# The gomo-cli app (apps/gomo-cli) and its vendored FTXUI; off so library consumers skip them.
option(GOMO_BUILD_CLI "Build the gomo-cli terminal app (POSIX only)" OFF)
# Example programs in examples/ (POSIX only); the presets turn it on so they cannot rot.
option(GOMO_BUILD_EXAMPLES "Build the example programs" OFF)
# WebAssembly module (gomo.wasm + gomo.js) built with Emscripten (ADR-12).
option(GOMO_BUILD_WASM "Build gomo.wasm and its JS glue (Emscripten only)" OFF)

function(gomo_enable_warnings target)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    if(GOMO_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  elseif(MSVC)
    target_compile_options(${target} PRIVATE /W4)
    if(GOMO_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  endif()
endfunction()

function(gomo_configure_library name)
  set(target gomo_${name})
  add_library(gomo::${name} ALIAS ${target})
  set_target_properties(${target} PROPERTIES EXPORT_NAME ${name})
  target_include_directories(${target} PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
  target_compile_features(${target} PUBLIC cxx_std_23)
  gomo_enable_warnings(${target})
  install(TARGETS ${target} EXPORT libgomoTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
endfunction()

if(GOMO_ENABLE_THREADS)
  find_package(Threads REQUIRED)
  set(gomo_sync_header cmake/synchronization-threaded.hpp)
else()
  set(gomo_sync_header cmake/synchronization-single.hpp)
endif()
configure_file("${gomo_sync_header}" include/gomo/detail/synchronization.hpp COPYONLY)

# Protocol-neutral core. It links nothing else (see scripts/check-core-deps.sh).
add_library(gomo_core STATIC src/core/position.cpp src/core/value.cpp src/core/command_port.cpp
                             src/core/token.cpp src/core/line_shape.cpp src/core/record.cpp)
gomo_configure_library(core)

# Line-oriented transport port and host-driven transport.
add_library(gomo_pump STATIC src/transport/pump_transport.cpp)
gomo_configure_library(pump)
set(gomo_adapter_transport gomo::pump)
if(GOMO_ENABLE_THREADS)
  add_library(gomo_transport STATIC src/transport/stream_transport.cpp)
  gomo_configure_library(transport)
  target_link_libraries(gomo_transport PUBLIC gomo::pump Threads::Threads)
  # Keep StreamTransport available to native consumers linking only an adapter.
  set(gomo_adapter_transport gomo::transport)
endif()

# Pure text-to-event parsers. Depend on the core only.
add_library(gomo_parse STATIC src/parse/gomocup_parser.cpp src/parse/gtp_parser.cpp
                              src/parse/shape_parser.cpp src/parse/frame.cpp)
gomo_configure_library(parse)
target_link_libraries(gomo_parse PUBLIC gomo::core)

# Hand-written JSON writer, reader and versioned schema codecs (ADR-12). Core only, no threads.
add_library(gomo_json STATIC src/json/writer.cpp src/json/reader.cpp src/json/schema.cpp)
gomo_configure_library(json)
target_link_libraries(gomo_json PUBLIC gomo::core)

# Engine profile model (ADR-05): protocol-neutral and I/O-free, on top of core and parse.
add_library(gomo_profile STATIC src/profile/profile.cpp src/profile/tokenizer.cpp
                         src/profile/loader.cpp src/profile/shapes.cpp
                         src/profile/completion.cpp src/profile/frames.cpp src/profile/options.cpp
                         src/profile/request.cpp)
gomo_configure_library(profile)
target_link_libraries(gomo_profile PUBLIC gomo::core gomo::parse)

# Deadline state machine with a scheduler supplied by the host.
add_library(gomo_deadline STATIC src/engine/deadline_engine.cpp)
gomo_configure_library(deadline)
target_link_libraries(gomo_deadline PUBLIC gomo::core)
if(GOMO_ENABLE_THREADS)
  target_link_libraries(gomo_deadline PUBLIC Threads::Threads)
  add_library(gomo_engine STATIC src/engine/blocking_search.cpp
                          src/engine/deadline_engine_threaded.cpp src/engine/thread_scheduler.cpp)
  gomo_configure_library(engine)
  target_link_libraries(gomo_engine PUBLIC gomo::deadline)
endif()

# Gomocup / Piskvork engine adapter.
add_library(gomo_gomocup STATIC src/gomocup/gomocup_engine.cpp src/gomocup/gomocup_encode.cpp
                         src/gomocup/gomocup_profile.cpp)
gomo_configure_library(gomocup)
target_link_libraries(gomo_gomocup PUBLIC gomo::core gomo::parse gomo::profile ${gomo_adapter_transport})

# GTP engine adapter (KataGomo Gomoku extensions).
add_library(gomo_gtp STATIC src/gtp/gtp_engine.cpp src/gtp/gtp_encode.cpp)
gomo_configure_library(gtp)
target_link_libraries(gomo_gtp PUBLIC gomo::core gomo::parse ${gomo_adapter_transport})

# KataGomo `gom` mode adapter.
add_library(gomo_katagomo STATIC src/katagomo/katagomo_engine.cpp src/katagomo/katagomo_encode.cpp)
gomo_configure_library(katagomo)
target_link_libraries(gomo_katagomo PUBLIC gomo::core gomo::parse ${gomo_adapter_transport})

# Handle-based JSON C API (ADR-12). Thread-free when GOMO_ENABLE_THREADS=OFF.
add_library(gomo_c STATIC src/c/gomo_c.cpp)
gomo_configure_library(c)
target_link_libraries(gomo_c PRIVATE gomo::core gomo::parse gomo::profile gomo::json gomo::pump
                                     gomo::deadline gomo::gomocup)

if(GOMO_ENABLE_THREADS AND UNIX)
  add_library(gomo_process STATIC src/process/process_transport.cpp)
  gomo_configure_library(process)
  target_link_libraries(gomo_process PUBLIC gomo::transport)
endif()

if(GOMO_BUILD_WASM)
  if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "GOMO_BUILD_WASM requires the Emscripten toolchain (use --preset wasm).")
  endif()
  add_executable(gomo_wasm src/wasm/gomo_wasm.cpp)
  target_link_libraries(gomo_wasm PRIVATE gomo::c)
  gomo_enable_warnings(gomo_wasm)
  set(gomo_wasm_exports
    "_gomo_schema_version,_gomo_create,_gomo_last_error,_gomo_destroy,_gomo_set_writer,"
    "_gomo_poll_command,_gomo_set_sink,_gomo_poll,_gomo_set_rules,_gomo_set_options,"
    "_gomo_start_search,_gomo_feed_line,_gomo_feed_closed,_gomo_tick,_gomo_stop,"
    "_gomo_send_raw,_gomo_capabilities,_gomo_state,_gomo_engine_info,_gomo_free,_malloc,_free")
  string(JOIN "" gomo_wasm_exports_str ${gomo_wasm_exports})
  set_target_properties(gomo_wasm PROPERTIES
    OUTPUT_NAME "gomo"
    SUFFIX ".js"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  target_link_options(gomo_wasm PRIVATE
    "--no-entry"
    "-sMODULARIZE=1"
    "-sEXPORT_NAME=createGomoModule"
    "-sENVIRONMENT=web,worker,node"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sALLOW_TABLE_GROWTH=1"
    "-sFILESYSTEM=0"
    "-sNO_EXIT_RUNTIME=1"
    "-sEXPORTED_FUNCTIONS=${gomo_wasm_exports_str}"
    "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToUTF8,lengthBytesUTF8,addFunction,removeFunction")
endif()

set(GOMO_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/libgomo")
set(gomo_native_headers)
if(NOT GOMO_ENABLE_THREADS)
  set(gomo_native_headers PATTERN "stream_transport.hpp" EXCLUDE
                          PATTERN "blocking_search.hpp" EXCLUDE
                          PATTERN "thread_scheduler.hpp" EXCLUDE
                          PATTERN "process" EXCLUDE)
endif()
install(DIRECTORY include/gomo DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}" ${gomo_native_headers})
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/include/gomo/detail/synchronization.hpp"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/gomo/detail")
install(EXPORT libgomoTargets NAMESPACE gomo:: DESTINATION "${GOMO_INSTALL_CMAKEDIR}")
configure_package_config_file(cmake/libgomoConfig.cmake.in
  "${CMAKE_CURRENT_BINARY_DIR}/libgomoConfig.cmake"
  INSTALL_DESTINATION "${GOMO_INSTALL_CMAKEDIR}"
  NO_SET_AND_CHECK_MACRO)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libgomoConfig.cmake"
  DESTINATION "${GOMO_INSTALL_CMAKEDIR}")

if(GOMO_BUILD_CLI AND TARGET gomo_process)
  add_subdirectory(apps/gomo-cli)
endif()

if(GOMO_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

if(BUILD_TESTING AND GOMO_ENABLE_THREADS)
  enable_testing()
  add_subdirectory(tests)
endif()
