# gomo-cli: terminal analysis tool for Gomocup engines (planning gomo-cli, ADR-03).
# Three layers: gomo_cli_core (protocol and TUI free), gomo_cli_engine (protocol wiring) and the
# gomo-cli executable (FTXUI). scripts/check-cli-deps.sh keeps the layers apart.

# Vendored FTXUI (third_party/ftxui/VERSION). SYSTEM keeps its headers out of our warnings, and
# gomo_enable_warnings is never applied to its targets.
set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(FTXUI_QUIET ON CACHE BOOL "" FORCE)
add_subdirectory(${PROJECT_SOURCE_DIR}/third_party/ftxui ${CMAKE_BINARY_DIR}/third_party/ftxui
                 EXCLUDE_FROM_ALL SYSTEM)

# Session state, command parser and view-models. Depends on the ports only.
add_library(gomo_cli_core STATIC core/version.cpp core/coord_notation.cpp
                               core/command_parser.cpp core/cli_args.cpp core/game.cpp
                               core/view_models.cpp core/event_queue.cpp core/protocol.cpp
                               core/session.cpp core/ui_state.cpp core/console.cpp
                               core/analysis.cpp core/extension_file.cpp core/text_escape.cpp
                               core/batch_runner.cpp core/standard_tags.cpp)
target_include_directories(gomo_cli_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(gomo_cli_core PUBLIC cxx_std_23)
target_compile_definitions(gomo_cli_core PRIVATE GOMO_CLI_VERSION="${PROJECT_VERSION}")
target_link_libraries(gomo_cli_core PUBLIC gomo::core gomo::profile Threads::Threads)
gomo_enable_warnings(gomo_cli_core)

# Protocol wiring: raw-log decorator (CLI-04), engine stack, protocol adapters and commands.
add_library(gomo_cli_engine STATIC wiring/raw_log_transport.cpp wiring/gomocup_protocol.cpp
                                   wiring/gtp_protocol.cpp wiring/katagomo_protocol.cpp
                                   wiring/engine_stack.cpp)
target_link_libraries(gomo_cli_engine PUBLIC gomo_cli_core gomo::gomocup gomo::gtp gomo::katagomo
                                             gomo::engine gomo::process gomo::parse)
gomo_enable_warnings(gomo_cli_engine)

# The TUI: renders view-models and turns keys into actions. Only these targets see FTXUI. The
# panels and the shell are a library so the snapshot tests (gomo_cli_tests) link the same code.
add_library(gomo_cli_tui STATIC tui/panels.cpp tui/shell.cpp)
target_link_libraries(gomo_cli_tui PUBLIC gomo_cli_core ftxui::component ftxui::dom ftxui::screen)
gomo_enable_warnings(gomo_cli_tui)

add_executable(gomo-cli tui/main.cpp)
target_link_libraries(gomo-cli PRIVATE gomo_cli_tui gomo_cli_engine)
gomo_enable_warnings(gomo-cli)
