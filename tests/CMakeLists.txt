add_executable(gomo_core_tests
  main.cpp
  core/coord_test.cpp
  core/position_test.cpp
  core/rules_test.cpp
  core/limits_test.cpp
  core/search_event_test.cpp
  core/engine_port_test.cpp
  core/command_port_test.cpp
  core/token_test.cpp
  core/line_shape_test.cpp
  core/record_test.cpp
  core/generic_line_test.cpp)
target_link_libraries(gomo_core_tests PRIVATE gomo::core)
# Vendored single header; SYSTEM keeps its own warnings out of our build.
target_include_directories(gomo_core_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_core_tests)
add_test(NAME port_sink COMMAND gomo_core_tests "-tc=port_sink*")
add_test(NAME port_contract COMMAND gomo_core_tests "-tc=port_contract*")
add_test(NAME cand1_defaults COMMAND gomo_core_tests "-tc=cand1_defaults*")
add_test(NAME cand1_equality COMMAND gomo_core_tests "-tc=cand1_equality*")
add_test(NAME cand1_compat COMMAND gomo_core_tests "-tc=cand1_compat*")
add_test(NAME ext01_is_terminal COMMAND gomo_core_tests "-tc=ext01_is_terminal*")
add_test(NAME ext02_core COMMAND gomo_core_tests "-tc=ext02_*")
add_test(NAME ext05_core COMMAND gomo_core_tests "-tc=ext05_*")
add_test(NAME ext06_core COMMAND gomo_core_tests "-tc=ext06_*")
# GRAM-01: typed lexical units of the core (include/gomo/core/token.hpp).
foreach(group lexer int count range score coord label move rate double duration token value)
  add_test(NAME gram01_${group} COMMAND gomo_core_tests "-tc=gram01_${group}*")
endforeach()
# GRAM-02: line shapes, builder and tiered matcher (include/gomo/core/line_shape.hpp).
foreach(group builder check head slots tiers order custom fallback)
  add_test(NAME gram02_${group} COMMAND gomo_core_tests "-tc=gram02_${group}*")
endforeach()
# GRAM-03: Record slots for key-value text (include/gomo/core/record.hpp).
foreach(group blank bar equals spec slot)
  add_test(NAME gram03_${group} COMMAND gomo_core_tests "-tc=gram03_${group}*")
endforeach()
# GRAM-04: guessed typed tokens in UnparsedEvent (token.hpp guessTokens, ShapeSet fallback).
foreach(group guess tokens equality fallback)
  add_test(NAME gram04_${group} COMMAND gomo_core_tests "-tc=gram04_${group}*")
endforeach()
add_test(NAME wkr05_score COMMAND gomo_core_tests "-tc=wkr05_*")
add_test(NAME wkr06_core COMMAND gomo_core_tests "-tc=wkr06_*")
add_test(NAME core_tests COMMAND gomo_core_tests)

add_executable(gomo_transport_tests
  main.cpp
  transport/stream_transport_test.cpp)
target_link_libraries(gomo_transport_tests PRIVATE gomo::transport)
target_include_directories(gomo_transport_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_transport_tests)
# One ctest entry per behaviour; each selects the doctest cases whose name starts with it.
foreach(group lines write close limit misc)
  add_test(NAME transport_${group}
           COMMAND gomo_transport_tests "-tc=transport_${group}*")
endforeach()

# EP-02: engine profile model and event mapping (include/gomo/profile/profile.hpp).
# EP-03: text loader and tokenizer (include/gomo/profile/loader.hpp, tokenizer.hpp).
# EP-04: profile shapes as Tier::User line shapes (include/gomo/profile/shapes.hpp).
# EP-05: profile command completion (include/gomo/profile/completion.hpp), ep05_completion.
# EP-07: frame, map and doc heads, profile frames (include/gomo/profile/frames.hpp).
add_executable(gomo_profile_tests main.cpp profile/profile_test.cpp profile/loader_test.cpp
                                  profile/shapes_test.cpp profile/completion_test.cpp
                                  profile/frames_test.cpp profile/wkr16_unless_test.cpp)
target_link_libraries(gomo_profile_tests PRIVATE gomo::profile Threads::Threads)
target_include_directories(gomo_profile_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_profile_tests)
foreach(group model map tags)
  add_test(NAME ep02_${group} COMMAND gomo_profile_tests "-tc=ep02_${group}*")
endforeach()
foreach(group load errors)
  add_test(NAME ep03_${group} COMMAND gomo_profile_tests "-tc=ep03_${group}*")
endforeach()
add_test(NAME ep04_shapes COMMAND gomo_profile_tests "-tc=ep04_shapes*")
add_test(NAME ep05_completion COMMAND gomo_profile_tests "-tc=ep05_completion*")
foreach(group frame map doc)
  add_test(NAME ep07_${group} COMMAND gomo_profile_tests "-tc=ep07_${group}*")
endforeach()
add_test(NAME wkr06_profile COMMAND gomo_profile_tests "-tc=wkr06_*")
add_test(NAME wkr07_syntax COMMAND gomo_profile_tests "-tc=wkr07_*")
add_test(NAME wkr16_unless COMMAND gomo_profile_tests "-tc=wkr16_*")

# WKR-08: capabilities declared in profiles, adapter defaults, requestStop and EngineInfo.
add_executable(gomo_wkr08_tests main.cpp profile/wkr08_capabilities_test.cpp)
target_link_libraries(gomo_wkr08_tests PRIVATE gomo::core gomo::profile gomo::parse gomo::gomocup
                                               gomo::gtp gomo::katagomo gomo::engine)
if(UNIX)
  target_link_libraries(gomo_wkr08_tests PRIVATE gomo::process)
  add_dependencies(gomo_wkr08_tests fake_gomocup)
  target_compile_definitions(gomo_wkr08_tests PRIVATE GOMO_FAKE_GOMOCUP="$<TARGET_FILE:fake_gomocup>")
endif()
target_include_directories(gomo_wkr08_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_wkr08_tests)
add_test(NAME wkr08_declare COMMAND gomo_wkr08_tests "-tc=wkr08_declare*")
add_test(NAME wkr08_info COMMAND gomo_wkr08_tests "-tc=wkr08_info*")

add_executable(gomo_smoke smoke/smoke.cpp)
target_link_libraries(gomo_smoke PRIVATE gomo::core)
gomo_enable_warnings(gomo_smoke)
add_test(NAME smoke COMMAND gomo_smoke)

add_executable(gomo_parse_tests
  main.cpp
  parse/gomocup_parser_test.cpp
  parse/legacy_gomocup_parser.cpp
  parse/gram06_gomocup_shapes_test.cpp
  parse/rapfi_format_test.cpp
  parse/gtp_parser_test.cpp
  parse/shape_parser_test.cpp
  parse/legacy_gtp_parser.cpp
  parse/gram07_gtp_parser_test.cpp
  parse/frame_test.cpp)
target_link_libraries(gomo_parse_tests PRIVATE gomo::parse)
target_compile_definitions(gomo_parse_tests PRIVATE
  GOMO_FIXTURE_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/gomocup"
  GOMO_GTP_FIXTURE_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/gtp")
target_include_directories(gomo_parse_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_parse_tests)
foreach(group messages move info unknown)
  add_test(NAME parse_${group}
           COMMAND gomo_parse_tests "-tc=parse_${group}*")
endforeach()
# GRAM-02: a shape set compiled to a parse::LineParser (include/gomo/parse/shape_parser.hpp).
foreach(group compile chain)
  add_test(NAME gram02_${group} COMMAND gomo_parse_tests "-tc=gram02_${group}*")
endforeach()
# GRAM-05: framing of multi-line engine output (include/gomo/parse/frame.hpp, gtpReplyFrame).
foreach(group check outside pv gtp terminal reset lifetime kinds)
  add_test(NAME gram05_${group} COMMAND gomo_parse_tests "-tc=gram05_${group}*")
endforeach()
# GRAM-06: the Gomocup parser on shapes, compared with a frozen copy of the old parser.
foreach(group same fixtures deviation tokens bench)
  add_test(NAME gram06_${group} COMMAND gomo_parse_tests "-tc=gram06_${group}*")
endforeach()
add_test(NAME wkr05_parse COMMAND gomo_parse_tests "-tc=wkr05_*")

add_executable(gomo_engine_tests
  main.cpp
  engine/blocking_search_test.cpp
  engine/deadline_engine_test.cpp
  engine/wkr01_scheduler_test.cpp)
target_link_libraries(gomo_engine_tests PRIVATE gomo::engine)
target_include_directories(gomo_engine_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_engine_tests)
add_test(NAME port_blocking COMMAND gomo_engine_tests "-tc=port_blocking*")
foreach(group timeout intime nodeadline callback serialization)
  add_test(NAME dead1_${group} COMMAND gomo_engine_tests "-tc=dead1_${group}*")
endforeach()
add_test(NAME wkr01_scheduler COMMAND gomo_engine_tests "-tc=wkr01_*")
add_test(NAME core4_failed_start COMMAND gomo_engine_tests "-tc=core4_failed_start*")
add_test(NAME ext02_engine COMMAND gomo_engine_tests "-tc=ext02_*")

add_executable(gomo_gomocup_tests
  main.cpp
  gomocup/gomocup_engine_test.cpp
  gomocup/gomocup_encode_test.cpp
  gomocup/gomocup_command_test.cpp
  gomocup/gomocup_profile_test.cpp
  gomocup/gomocup_profile_command_test.cpp
  gomocup/gomocup_frames_test.cpp
  gomocup/wkr04_test.cpp
  gomocup/wkr09_options_test.cpp
  gomocup/wkr10_desync_test.cpp
  gomocup/wkr11_request_template_test.cpp
  gomocup/wkr15_multi_pv_test.cpp)
target_link_libraries(gomo_gomocup_tests PRIVATE gomo::gomocup gomo::engine)
target_include_directories(gomo_gomocup_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(gomo_gomocup_tests PRIVATE
  GOMO_WKR07_FIXTURES="${PROJECT_SOURCE_DIR}/tests/fixtures/gomocup/rapfi-v3"
  GOMO_WKR07_PROFILE="${PROJECT_SOURCE_DIR}/apps/gomo-cli/examples/rapfi-v3.ext")
gomo_enable_warnings(gomo_gomocup_tests)
add_test(NAME wkr04_gomocup COMMAND gomo_gomocup_tests "-tc=wkr04_*")
add_test(NAME wkr06_gomocup COMMAND gomo_gomocup_tests "-tc=wkr06_*")
add_test(NAME wkr07_rapfi_blocks COMMAND gomo_gomocup_tests "-tc=wkr07_*")
add_test(NAME wkr09_option COMMAND gomo_gomocup_tests "-tc=wkr09_option*")
add_test(NAME wkr09_limits COMMAND gomo_gomocup_tests "-tc=wkr09_limits*")
add_test(NAME wkr10_loader COMMAND gomo_gomocup_tests "-tc=wkr10_loader*")
add_test(NAME wkr10_desync COMMAND gomo_gomocup_tests "-tc=wkr10_desync*")
add_test(NAME wkr11_loader COMMAND gomo_gomocup_tests "-tc=wkr11_loader*")
add_test(NAME wkr11_script COMMAND gomo_gomocup_tests "-tc=wkr11_script*")
add_test(NAME wkr11_root_exclusions COMMAND gomo_gomocup_tests "-tc=wkr11_root_exclusions*")
add_test(NAME wkr15_multi_pv COMMAND gomo_gomocup_tests "-tc=wkr15_multi_pv*")
add_test(NAME wkr17_encode COMMAND gomo_gomocup_tests "-tc=wkr17_encode*,wkr17_loader*")
add_test(NAME wkr17_other COMMAND gomo_gomocup_tests "-tc=wkr17_other*")
foreach(group sequence rules events warning stop closed rect deadline)
  add_test(NAME gomo_${group} COMMAND gomo_gomocup_tests "-tc=gomo_${group}*")
endforeach()
add_test(NAME ext02_gomocup COMMAND gomo_gomocup_tests "-tc=ext02_*")
add_test(NAME ext03_gomocup COMMAND gomo_gomocup_tests "-tc=ext03_*")
add_test(NAME ep04_gomocup COMMAND gomo_gomocup_tests "-tc=ep04_gomocup*")
add_test(NAME ep05_gomocup COMMAND gomo_gomocup_tests "-tc=ep05_gomocup*")
# EP-09: GomocupEngine assembles profile frames (GomocupFrames, gomocupProfileFrames).
foreach(group frames abort profile)
  add_test(NAME ep09_${group} COMMAND gomo_gomocup_tests "-tc=ep09_${group}*")
endforeach()
add_test(NAME ext05_gomocup COMMAND gomo_gomocup_tests "-tc=ext05_*")
add_test(NAME ext09_gomocup COMMAND gomo_gomocup_tests "-tc=ext09_gomocup*")
foreach(group default custom refuse board_block)
  add_test(NAME ext07_${group} COMMAND gomo_gomocup_tests "-tc=ext07_${group}*")
endforeach()

if(UNIX)
  add_executable(gomo_process_tests
    main.cpp
    process/process_transport_test.cpp)
  target_link_libraries(gomo_process_tests PRIVATE gomo::process)
  target_include_directories(gomo_process_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
  gomo_enable_warnings(gomo_process_tests)
  foreach(group lines roundtrip close exit spawnfail limit group orphan sigpipe nohandler)
    add_test(NAME proc_${group} COMMAND gomo_process_tests "-tc=proc_${group}*")
  endforeach()
  add_test(NAME trans01_close_callback COMMAND gomo_process_tests "-tc=trans01_*")
  add_test(NAME wkr04_process COMMAND gomo_process_tests "-tc=wkr04_process*")
  add_executable(gomo_trans02_tests
    main.cpp
    process/trans02_deadline_test.cpp)
  target_link_libraries(gomo_trans02_tests PRIVATE gomo::process gomo::gomocup gomo::engine)
  target_include_directories(gomo_trans02_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
  gomo_enable_warnings(gomo_trans02_tests)
  add_test(NAME trans02_full_pipe COMMAND gomo_trans02_tests "-tc=trans02_full_pipe*")
  foreach(group relative_program bare_name absolute_program)
    add_test(NAME cli12_${group} COMMAND gomo_process_tests "-tc=cli12_${group}*")
  endforeach()
endif()
add_test(NAME gomo2_parse COMMAND gomo_parse_tests "-tc=gomo2_parse*")
add_test(NAME gomo2_fixtures COMMAND gomo_parse_tests "-tc=gomo2_fixtures*")
foreach(group ranks forms fixture)
  add_test(NAME gomo7_${group} COMMAND gomo_parse_tests "-tc=gomo7_${group}*")
endforeach()

# Live cases use GOMO_RAPFI, GOMO_RAPFI_V2 or GOMO_RAPFI_V3 to select a real Rapfi binary.
if(UNIX)
  add_executable(gomo_live_tests
    main.cpp
    live/rapfi_live_test.cpp
    live/engine_destructor_test.cpp)
  target_link_libraries(gomo_live_tests PRIVATE
    gomo::gomocup gomo::gtp gomo::katagomo gomo::parse gomo::process gomo::engine)
  target_include_directories(gomo_live_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
  gomo_enable_warnings(gomo_live_tests)
  foreach(group live stop close deadline)
    add_test(NAME gomo2_${group} COMMAND gomo_live_tests "-tc=gomo2_${group}*")
    set_tests_properties(gomo2_${group} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED")
  endforeach()
  add_test(NAME gomo7_live COMMAND gomo_live_tests "-tc=gomo7_live*")
  set_tests_properties(gomo7_live PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED")
  add_test(NAME ext09_live COMMAND gomo_live_tests "-tc=ext09_live*")
  set_tests_properties(ext09_live PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED")
  add_test(NAME ext10_live COMMAND gomo_live_tests "-tc=ext10_live*")
  set_tests_properties(ext10_live PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED")
  # LIVE-02: needs no real Rapfi; the scripted engine never answers.
  add_dependencies(gomo_live_tests fake_gomocup)
  target_compile_definitions(gomo_live_tests PRIVATE GOMO_FAKE_GOMOCUP="$<TARGET_FILE:fake_gomocup>")
  add_test(NAME live02_abandon COMMAND gomo_live_tests "-tc=live02_abandon*")
  # LIVE-04: the engine destructors close their transport; no CloseOnUnwind here.
  foreach(group gomocup gtp katagomo unopened)
    add_test(NAME live04_${group} COMMAND gomo_live_tests "-tc=live04_${group}*")
  endforeach()
endif()

foreach(group header vertex analyze total)
  add_test(NAME gtp_${group} COMMAND gomo_parse_tests "-tc=gtp_${group}*")
endforeach()
foreach(group probe fixtures candidates robust)
  add_test(NAME gtp7_${group} COMMAND gomo_parse_tests "-tc=gtp7_${group}*")
endforeach()
# GRAM-07: GTP parsers on the lexical units, compared with a frozen copy of the old parsers.
foreach(group analyze vertex header numbers)
  add_test(NAME gram07_parse_${group} COMMAND gomo_parse_tests "-tc=gram07_parse_${group}*")
endforeach()

add_executable(gomo_gtp_tests
  main.cpp
  gtp/gtp_engine_test.cpp
  gtp/gtp_command_test.cpp
  gtp/gram07_gtp_engine_test.cpp)
target_link_libraries(gomo_gtp_tests PRIVATE gomo::gtp)
target_include_directories(gomo_gtp_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_gtp_tests)
foreach(group sequence result rules lifecycle)
  add_test(NAME gtp2_${group} COMMAND gomo_gtp_tests "-tc=gtp2_${group}*")
endforeach()
add_test(NAME ext05_gtp COMMAND gomo_gtp_tests "-tc=ext05_*")
add_test(NAME ext09_gtp COMMAND gomo_gtp_tests "-tc=ext09_gtp*")
foreach(group default builder custom analyze refuse)
  add_test(NAME ext08_gtp_${group} COMMAND gomo_gtp_tests "-tc=ext08_gtp_${group}*")
endforeach()
add_test(NAME wkr06_gtp COMMAND gomo_gtp_tests "-tc=wkr06_*")

add_executable(gomo_katagomo_tests
  main.cpp
  katagomo/katagomo_engine_test.cpp
  katagomo/katagomo_command_test.cpp
  katagomo/gram07_katagomo_test.cpp)
target_link_libraries(gomo_katagomo_tests PRIVATE gomo::katagomo)
target_include_directories(gomo_katagomo_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_katagomo_tests)
foreach(group sequence rules limits events)
  add_test(NAME kata_${group} COMMAND gomo_katagomo_tests "-tc=kata_${group}*")
endforeach()
add_test(NAME ext05_katagomo COMMAND gomo_katagomo_tests "-tc=ext05_*")
add_test(NAME ext09_kata COMMAND gomo_katagomo_tests "-tc=ext09_kata*")
foreach(group default builder custom refuse)
  add_test(NAME ext08_kata_${group} COMMAND gomo_katagomo_tests "-tc=ext08_kata_${group}*")
endforeach()
add_test(NAME wkr06_katagomo COMMAND gomo_katagomo_tests "-tc=wkr06_*")
foreach(group sequence stream errors)
  add_test(NAME gtp3_${group} COMMAND gomo_gtp_tests "-tc=gtp3_${group}*")
endforeach()
add_test(NAME gtp4_message COMMAND gomo_gtp_tests "-tc=gtp4_message*")
add_test(NAME gtp5_text COMMAND gomo_gtp_tests "-tc=gtp5_text*")
add_test(NAME gtp6_raw COMMAND gomo_gtp_tests "-tc=gtp6_raw*")
add_test(NAME gtp7_engine COMMAND gomo_gtp_tests "-tc=gtp7_engine*")
add_test(NAME port3_gtp COMMAND gomo_gtp_tests "-tc=port3_gtp*")
add_test(NAME port3_kata COMMAND gomo_katagomo_tests "-tc=port3_kata*")
add_test(NAME port3_gomocup COMMAND gomo_gomocup_tests "-tc=port3_gomocup*")
add_test(NAME ext04_gtp COMMAND gomo_gtp_tests "-tc=ext04_gtp*")
add_test(NAME ext04_kata COMMAND gomo_katagomo_tests "-tc=ext04_kata*")
add_test(NAME ext02_kata COMMAND gomo_katagomo_tests "-tc=ext02_kata*")
foreach(exe core gomocup gtp katagomo)
  add_test(NAME ext10_${exe} COMMAND gomo_${exe}_tests "-tc=ext10_*")
endforeach()
# GRAM-07: GtpEngine on the reply frame; KataGomoEngine stays line-based.
foreach(group reply body parser analysis)
  add_test(NAME gram07_engine_${group} COMMAND gomo_gtp_tests "-tc=gram07_engine_${group}*")
endforeach()
add_test(NAME gram07_kata COMMAND gomo_katagomo_tests "-tc=gram07_kata*")

add_executable(gomo_deadline_adapter_tests
  main.cpp
  engine/deadline_adapters_test.cpp
  engine/deadline_command_test.cpp)
target_link_libraries(gomo_deadline_adapter_tests PRIVATE gomo::engine gomo::gtp gomo::katagomo)
target_include_directories(gomo_deadline_adapter_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_deadline_adapter_tests)
foreach(group gtp kata)
  add_test(NAME dead2_${group} COMMAND gomo_deadline_adapter_tests "-tc=dead2_${group}*")
endforeach()
add_test(NAME ext10_deadline_adapters COMMAND gomo_deadline_adapter_tests "-tc=ext10_*")

# GRAM-09: setter command shape, format(Value) on lex formatters, byte-identical encoders.
add_executable(gomo_encode_tests
  main.cpp
  encode/legacy_encoders.cpp
  encode/gram09_encode_test.cpp)
target_link_libraries(gomo_encode_tests PRIVATE gomo::gomocup gomo::gtp gomo::katagomo)
target_include_directories(gomo_encode_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_encode_tests)
foreach(group setter value gomocup board gtp katagomo)
  add_test(NAME gram09_${group} COMMAND gomo_encode_tests "-tc=gram09_${group}*")
endforeach()

# Fails when a doctest case above is run by no ctest entry (needs the built tree).
add_test(NAME ctest_coverage
         COMMAND ${PROJECT_SOURCE_DIR}/scripts/check-ctest-coverage.sh ${PROJECT_BINARY_DIR})

# Style checks over the whole tree (rule: .claude/rules/coding-style.md).
add_test(NAME style_line_length
         COMMAND ${PROJECT_SOURCE_DIR}/scripts/check-line-length.sh include src tests apps)
add_test(NAME style_doc_comments
         COMMAND ${PROJECT_SOURCE_DIR}/scripts/check-doc-comments.sh include apps/gomo-cli/core)
add_test(NAME style_format
         COMMAND ${PROJECT_SOURCE_DIR}/scripts/check-format.sh)

# BUILD-01: the Release preset (-O3, warnings as errors) must build; g++ reports some warnings
# only after inlining. Incremental after the first run; skip with `ctest -LE release_build`.
add_test(NAME build_release COMMAND ${PROJECT_SOURCE_DIR}/scripts/check-release-build.sh)
set_tests_properties(build_release PROPERTIES LABELS release_build TIMEOUT 1800 RUN_SERIAL TRUE)

# A scripted Gomocup engine (CLI-05) for the gomo-cli tests and the example runs (DIST-02).
if(UNIX)
  add_executable(fake_gomocup fake_engine/fake_gomocup.cpp)
  gomo_enable_warnings(fake_gomocup)
endif()

# DIST-02: each example runs against the fake engine, never a real one; the output is checked.
if(TARGET gomo_example_search AND TARGET fake_gomocup)
  set(fake "$<TARGET_FILE:fake_gomocup>")
  add_test(NAME example_search COMMAND gomo_example_search ${fake})
  set_tests_properties(example_search PROPERTIES PASS_REGULAR_EXPRESSION "best move [0-9]+,[0-9]+")
  add_test(NAME example_stop COMMAND gomo_example_stop ${fake} --think)
  set_tests_properties(example_stop PROPERTIES
    PASS_REGULAR_EXPRESSION "stopping\nstopped, best move [0-9]+,[0-9]+")
  add_test(NAME example_custom_parser
           COMMAND gomo_example_custom_parser ${fake}
                   --replay ${PROJECT_SOURCE_DIR}/tests/fixtures/examples/vcf-line.txt)
  set_tests_properties(example_custom_parser PROPERTIES
    PASS_REGULAR_EXPRESSION "custom event vcf: move=7,7 depth=9\nbest move [0-9]+,[0-9]+")
  add_test(NAME example_deadline COMMAND gomo_example_deadline ${fake} --silent)
  set_tests_properties(example_deadline PROPERTIES
    PASS_REGULAR_EXPRESSION "engine error: engine did not answer")
  # PASS_REGULAR_EXPRESSION ignores the exit code, so a refusal or a sanitizer report must still
  # fail the test. A lost stop() or deadline hangs, so the timeout is short.
  set_tests_properties(example_search example_stop example_custom_parser example_deadline
    PROPERTIES FAIL_REGULAR_EXPRESSION "usage:|search refused|Sanitizer" TIMEOUT 30)
endif()

# gomo-cli tests (planning gomo-cli). Only when the app is built.
if(TARGET gomo_cli_core)
  add_executable(gomo_cli_tests main.cpp cli/wake_test.cpp cli/coord_notation_test.cpp
                                cli/command_parser_test.cpp cli/cli_args_test.cpp
                                cli/game_test.cpp cli/view_models_test.cpp
                                cli/event_queue_test.cpp cli/raw_log_transport_test.cpp
                                cli/session_test.cpp cli/ui_state_test.cpp cli/tui_test.cpp
                                cli/console_test.cpp cli/analysis_test.cpp
                                cli/extension_file_test.cpp cli/extension_session_test.cpp
                                cli/text_escape_test.cpp cli/restart_status_test.cpp
                                cli/custom_panel_test.cpp cli/cli18_test.cpp cli/cli19_test.cpp
                                cli/cli20_test.cpp cli/cli21_test.cpp cli/cli22_test.cpp
                                cli/cli23_test.cpp cli/cli24_test.cpp cli/cli25_test.cpp
                                cli/legacy_ext_rules.cpp cli/legacy/extension_file.cpp
                                cli/legacy/gomocup_protocol.cpp cli/legacy/to_profile.cpp
                                cli/gram08_rules_test.cpp
                                cli/gram10_info_test.cpp cli/ep03_oracle_test.cpp
                                cli/ep04_oracle_test.cpp cli/ep05_oracle_test.cpp
                                cli/ep06_test.cpp cli/ep10_test.cpp)
  target_link_libraries(gomo_cli_tests PRIVATE gomo_cli_engine gomo_cli_tui ftxui::component
                                               ftxui::dom ftxui::screen)
  target_include_directories(gomo_cli_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
  gomo_enable_warnings(gomo_cli_tests)
  add_test(NAME cli01_wake COMMAND gomo_cli_tests "-tc=cli01_wake*")
  add_test(NAME ep03_oracle COMMAND gomo_cli_tests "-tc=ep03_oracle*")
  add_test(NAME ep04_oracle COMMAND gomo_cli_tests "-tc=ep04_oracle*")
  add_test(NAME ep05_oracle COMMAND gomo_cli_tests "-tc=ep05_oracle*")
  add_test(NAME ep06_loader COMMAND gomo_cli_tests "-tc=ep06_loader*")
  add_test(NAME ep06_wiring COMMAND gomo_cli_tests "-tc=ep06_wiring*")
  # EP-06: gomo-cli headless over fake_gomocup with --ext files, against goldens from before EP-06.
  add_test(NAME ep06_batch
           COMMAND ${PROJECT_SOURCE_DIR}/tests/cli/ep06_batch.sh $<TARGET_FILE:gomo-cli>
                   $<TARGET_FILE:fake_gomocup> ${PROJECT_SOURCE_DIR})
  # EP-10: gomo-cli on profile frames, doc text and the standard tags.
  foreach(group frames tags help)
    add_test(NAME ep10_${group} COMMAND gomo_cli_tests "-tc=ep10_${group}*")
  endforeach()
  add_test(NAME ep10_batch COMMAND ${PROJECT_SOURCE_DIR}/tests/cli/ep10_batch.sh
                                   $<TARGET_FILE:gomo-cli> $<TARGET_FILE:fake_gomocup>)
  foreach(group coord token parser complete args)
    add_test(NAME cli02_${group} COMMAND gomo_cli_tests "-tc=cli02_${group}*")
  endforeach()
  foreach(group undo jump layout rules new bounds save load view)
    add_test(NAME cli03_${group} COMMAND gomo_cli_tests "-tc=cli03_${group}*")
  endforeach()
  foreach(group kind queue wake gen order classify close threads)
    add_test(NAME cli04_${group} COMMAND gomo_cli_tests "-tc=cli04_${group}*")
  endforeach()
  # CLI-05: the scripted Gomocup engine, run by absolute path (ProcessTransport chdirs first).
  add_dependencies(gomo_cli_tests fake_gomocup)
  target_compile_definitions(gomo_cli_tests PRIVATE
    GOMO_FAKE_GOMOCUP="$<TARGET_FILE:fake_gomocup>"
    GOMO_FIXTURE_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/gomocup")
  foreach(group search stop force error refuse cmd timeout death restart blocking encode about
                sink)
    add_test(NAME cli05_${group} COMMAND gomo_cli_tests "-tc=cli05_${group}*")
  endforeach()
  # CLI-06: UI state and session additions in core, panel snapshots and shell keys in the TUI.
  foreach(group focus cursor selection overlay pv jump board marks frame movelist keys)
    add_test(NAME cli06_${group} COMMAND gomo_cli_tests "-tc=cli06_${group}*")
  endforeach()
  # CLI-07: console log, command line and status bar (core), their panels and the shell routing.
  foreach(group console filter pause bound multiline history complete parse route status about
                save layout)
    add_test(NAME cli07_${group} COMMAND gomo_cli_tests "-tc=cli07_${group}*")
  endforeach()
  # CLI-08: analysis report and view (core), YXANALZ completion against the fake engine, the
  # analysis panel and its keys.
  foreach(group parse report nps score select yxanalz analyze offboard entries novalid unsupported
                stop force preview panel keys)
    add_test(NAME cli08_${group} COMMAND gomo_cli_tests "-tc=cli08_${group}*")
  endforeach()
  # CLI-09: the extension file (core), its Gomocup wiring and the session against the fake engine.
  foreach(group load malformed args parser encode rules threads session entries)
    add_test(NAME cli09_${group} COMMAND gomo_cli_tests "-tc=cli09_${group}*")
  endforeach()
  # CLI-15: a force the library refuses leaves the running Until as it was.
  add_test(NAME cli15_refused COMMAND gomo_cli_tests "-tc=cli15_refused*")
  # CLI-13: the shared escape rule and cap (core), ABOUT and ERROR text against the fake engine.
  foreach(group escape cap about error)
    add_test(NAME cli13_${group} COMMAND gomo_cli_tests "-tc=cli13_${group}*")
  endforeach()
  # CLI-17: a pending forced command resets the analysis panel only when it would unforced.
  foreach(group keep reset)
    add_test(NAME cli17_${group} COMMAND gomo_cli_tests "-tc=cli17_${group}*")
  endforeach()
  # CLI-16: the restart mark and status (core), the deferred restart's frame order in the shell.
  foreach(group mark status order merge quit keys)
    add_test(NAME cli16_${group} COMMAND gomo_cli_tests "-tc=cli16_${group}*")
  endforeach()
  # CLI-14: parse-rule CustomEvents in the analysis panel's custom area (session, view, panel).
  foreach(group session view panel)
    add_test(NAME cli14_${group} COMMAND gomo_cli_tests "-tc=cli14_${group}*")
  endforeach()
  # CLI-18: protocol-neutral analysis status, ProtocolCommands::supports, injected Shell FileIo.
  foreach(group neutral supports fileio)
    add_test(NAME cli18_${group} COMMAND gomo_cli_tests "-tc=cli18_${group}*")
  endforeach()
  # CLI-19: multi-protocol wiring (--protocol gomocup|gtp|katagomo) and fake-transport sessions.
  foreach(group args protocols gtp katagomo)
    add_test(NAME cli19_${group} COMMAND gomo_cli_tests "-tc=cli19_${group}*")
  endforeach()
  # CLI-20: Unicode board aesthetics, hoshi, score colors, and auto-hiding empty analysis columns.
  foreach(group ascii_flag unicode_board score_colors autohide_cols)
    add_test(NAME cli20_${group} COMMAND gomo_cli_tests "-tc=cli20_${group}*")
  endforeach()
  # CLI-21: responsive layout, panel toggles, status/footer split, and Analysis in Tab cycle.
  foreach(group tab_cycle toggles responsive status_footer)
    add_test(NAME cli21_${group} COMMAND gomo_cli_tests "-tc=cli21_${group}*")
  endforeach()
  # CLI-22: CommandLine UTF-8 cursor editing, cursor rendering, and multi-word Tab completion.
  foreach(group cursor_utf8 render_cursor complete_multi)
    add_test(NAME cli22_${group} COMMAND gomo_cli_tests "-tc=cli22_${group}*")
  endforeach()
  # CLI-23: in-app help overlay, analysis Enter-to-play, and basic FTXUI mouse clicks.
  foreach(group help_overlay analysis_enter mouse)
    add_test(NAME cli23_${group} COMMAND gomo_cli_tests "-tc=cli23_${group}*")
  endforeach()
  # CLI-24: short CLI flags, documented usage(), --load, and short command aliases.
  foreach(group short_flags usage aliases)
    add_test(NAME cli24_${group} COMMAND gomo_cli_tests "-tc=cli24_${group}*")
  endforeach()
  # CLI-25: headless batch mode (--batch / --script, plain text + --json) without FTXUI.
  foreach(group args plain json errors)
    add_test(NAME cli25_${group} COMMAND gomo_cli_tests "-tc=cli25_${group}*")
  endforeach()
  # GRAM-08: extension parse rules as tier-2 shapes, compared with a frozen copy of the old code.
  foreach(group field same terminal about warn samples)
    add_test(NAME gram08_${group} COMMAND gomo_cli_tests "-tc=gram08_${group}*")
  endforeach()
  # GRAM-10: gomo-cli INFO lines through formatSetter, compared with lines frozen before the change.
  foreach(group setup request analyze extension)
    add_test(NAME gram10_${group} COMMAND gomo_cli_tests "-tc=gram10_${group}*")
  endforeach()
  add_test(NAME wkr05_cli COMMAND gomo_cli_tests "-tc=wkr05_*")
endif()
add_test(NAME cli01_deps COMMAND ${PROJECT_SOURCE_DIR}/scripts/check-cli-deps.sh)

# Absolute install destinations cannot be staged safely with --prefix.
if(NOT CMAKE_CROSSCOMPILING AND NOT IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}"
   AND NOT IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
  configure_file(dist/install_consumer.cmake.in install_consumer.cmake @ONLY)
  add_test(NAME dist01_install_consumer
           COMMAND "${CMAKE_COMMAND}" "-Dconfig=$<CONFIG>"
                   -P "${CMAKE_CURRENT_BINARY_DIR}/install_consumer.cmake")
endif()

# WKR-02: PumpTransport for single-thread hosts (include/gomo/transport/pump_transport.hpp).
add_executable(gomo_wkr02_tests main.cpp transport/wkr02_pump_test.cpp)
target_link_libraries(gomo_wkr02_tests PRIVATE gomo::gomocup gomo::transport)
target_include_directories(gomo_wkr02_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_wkr02_tests)
add_test(NAME wkr02_order COMMAND gomo_wkr02_tests "-tc=wkr02_order*")
add_test(NAME wkr02_pump COMMAND gomo_wkr02_tests "-tc=wkr02_pump*")

# WKR-12: gomo_json writer, reader and versioned schema codecs (include/gomo/json/).
add_executable(gomo_json_tests main.cpp json/wkr12_json_test.cpp)
target_link_libraries(gomo_json_tests PRIVATE gomo::json)
target_include_directories(gomo_json_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_json_tests)
foreach(group codec events types)
  add_test(NAME wkr12_${group} COMMAND gomo_json_tests "-tc=wkr12_${group}*")
endforeach()

# WKR-13: handle-based JSON C API (include/gomo/c/gomo.h).
add_executable(gomo_c_tests main.cpp c/wkr13_c_api_test.cpp)
target_link_libraries(gomo_c_tests PRIVATE gomo::c gomo::json)
target_compile_definitions(gomo_c_tests PRIVATE
  GOMO_WKR13_PROFILE="${PROJECT_SOURCE_DIR}/apps/gomo-cli/examples/rapfi-v3.ext")
if(UNIX)
  target_link_libraries(gomo_c_tests PRIVATE gomo::process)
  add_dependencies(gomo_c_tests fake_gomocup)
  target_compile_definitions(gomo_c_tests PRIVATE GOMO_FAKE_GOMOCUP="$<TARGET_FILE:fake_gomocup>")
endif()
target_include_directories(gomo_c_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
gomo_enable_warnings(gomo_c_tests)
add_test(NAME wkr13_drive COMMAND gomo_c_tests "-tc=wkr13_drive*")
add_test(NAME wkr13_bad_input COMMAND gomo_c_tests "-tc=wkr13_bad_input*")
add_test(NAME wkr18_fields COMMAND gomo_c_tests "-tc=wkr18_fields*")
add_test(NAME wkr18_invalid COMMAND gomo_c_tests "-tc=wkr18_invalid*")
add_test(NAME wkr19_fatal COMMAND gomo_c_tests "-tc=wkr19_fatal*")
add_test(NAME wkr19_margin COMMAND gomo_c_tests "-tc=wkr19_margin*")
