cmake_minimum_required(VERSION 3.25)
project(libgomo VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GOMO_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
# The gomo-cli app (apps/gomo-cli) and its vendored FTXUI; off so library consumers skip them.
option(GOMO_BUILD_CLI "Build the gomo-cli terminal app (POSIX only)" OFF)
# Example programs in examples/ (POSIX only); the presets turn it on so they cannot rot.
option(GOMO_BUILD_EXAMPLES "Build the example programs" OFF)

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
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
  target_compile_features(${target} PUBLIC cxx_std_23)
  gomo_enable_warnings(${target})
  install(TARGETS ${target} EXPORT libgomoTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
endfunction()

# Protocol-neutral core. It links nothing else (see scripts/check-core-deps.sh).
add_library(gomo_core STATIC src/core/position.cpp src/core/value.cpp src/core/command_port.cpp
                             src/core/token.cpp src/core/line_shape.cpp src/core/record.cpp)
gomo_configure_library(core)

# Line-oriented text channel to an engine. Independent of the core; may use threads and streams.
find_package(Threads REQUIRED)
add_library(gomo_transport STATIC src/transport/stream_transport.cpp
                                 src/transport/pump_transport.cpp)
gomo_configure_library(transport)
target_link_libraries(gomo_transport PUBLIC Threads::Threads)

# Pure text-to-event parsers. Depend on the core only.
add_library(gomo_parse STATIC src/parse/gomocup_parser.cpp src/parse/gtp_parser.cpp
                              src/parse/shape_parser.cpp src/parse/frame.cpp)
gomo_configure_library(parse)
target_link_libraries(gomo_parse PUBLIC gomo::core)

# Engine profile model (ADR-05): protocol-neutral and I/O-free, on top of core and parse.
add_library(gomo_profile STATIC src/profile/profile.cpp src/profile/tokenizer.cpp
                         src/profile/loader.cpp src/profile/shapes.cpp
                         src/profile/completion.cpp src/profile/frames.cpp)
gomo_configure_library(profile)
target_link_libraries(gomo_profile PUBLIC gomo::core gomo::parse)

# Blocking helpers on top of the engine port. Uses threads, so it is not part of the core.
add_library(gomo_engine STATIC src/engine/blocking_search.cpp src/engine/deadline_engine.cpp
                        src/engine/thread_scheduler.cpp)
gomo_configure_library(engine)
target_link_libraries(gomo_engine PUBLIC gomo::core Threads::Threads)

# Gomocup / Piskvork engine adapter.
add_library(gomo_gomocup STATIC src/gomocup/gomocup_engine.cpp src/gomocup/gomocup_encode.cpp
                         src/gomocup/gomocup_profile.cpp)
gomo_configure_library(gomocup)
target_link_libraries(gomo_gomocup PUBLIC gomo::core gomo::parse gomo::profile gomo::transport)

# GTP engine adapter (KataGomo Gomoku extensions).
add_library(gomo_gtp STATIC src/gtp/gtp_engine.cpp src/gtp/gtp_encode.cpp)
gomo_configure_library(gtp)
target_link_libraries(gomo_gtp PUBLIC gomo::core gomo::parse gomo::transport)

# KataGomo `gom` mode adapter.
add_library(gomo_katagomo STATIC src/katagomo/katagomo_engine.cpp src/katagomo/katagomo_encode.cpp)
gomo_configure_library(katagomo)
target_link_libraries(gomo_katagomo PUBLIC gomo::core gomo::parse gomo::transport)

if(UNIX)
  add_library(gomo_process STATIC src/process/process_transport.cpp)
  gomo_configure_library(process)
  target_link_libraries(gomo_process PUBLIC gomo::transport)
endif()

set(GOMO_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/libgomo")
install(DIRECTORY include/gomo DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(EXPORT libgomoTargets NAMESPACE gomo:: DESTINATION "${GOMO_INSTALL_CMAKEDIR}")
configure_package_config_file(cmake/libgomoConfig.cmake.in
  "${CMAKE_CURRENT_BINARY_DIR}/libgomoConfig.cmake"
  INSTALL_DESTINATION "${GOMO_INSTALL_CMAKEDIR}"
  NO_SET_AND_CHECK_MACRO)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libgomoConfig.cmake"
  DESTINATION "${GOMO_INSTALL_CMAKEDIR}")

if(GOMO_BUILD_CLI AND UNIX)
  add_subdirectory(apps/gomo-cli)
endif()

if(GOMO_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

enable_testing()
add_subdirectory(tests)
