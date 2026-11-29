# Small programs for library consumers (DIST-02). Each uses only public gomo/ headers and gomo::
# targets, as a consumer of the installed package would. Nothing here is installed. The ctests
# that run them against the fake engine are in tests/CMakeLists.txt.

# Every example starts its engine as a child process, so they need gomo::process (POSIX).
if(NOT TARGET gomo::process)
  message(STATUS "libgomo examples skipped: gomo::process is not built on this platform")
  return()
endif()

foreach(name search stop custom_parser deadline)
  add_executable(gomo_example_${name} ${name}.cpp)
  gomo_enable_warnings(gomo_example_${name})
endforeach()
target_link_libraries(gomo_example_search PRIVATE gomo::gomocup gomo::engine gomo::process)
target_link_libraries(gomo_example_stop PRIVATE gomo::gomocup gomo::process)
target_link_libraries(gomo_example_custom_parser PRIVATE gomo::gomocup gomo::parse gomo::process)
target_link_libraries(gomo_example_deadline PRIVATE gomo::gomocup gomo::engine gomo::process)
