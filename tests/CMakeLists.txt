find_package(Threads REQUIRED)
find_package(Python3 COMPONENTS Interpreter QUIET)

function(whynot_add_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE whynot::whynot Threads::Threads)
  whynot_configure_target(${name})
  add_test(NAME ${name} COMMAND ${name})
endfunction()

if(MSVC)
  add_compile_options(/wd4324) # alloc.cpp: padding from alignas(64) is intended
endif()

whynot_add_test(contract contract.cpp)
whynot_add_test(contract_reversed contract_reversed.cpp)
whynot_add_test(core core.cpp)
whynot_add_test(bulk bulk.cpp)
whynot_add_test(buffered buffered.cpp)
whynot_add_test(report report.cpp)
whynot_add_test(csv csv.cpp)
whynot_add_test(extras extras.cpp)
whynot_add_test(workers workers.cpp)
whynot_add_test(multi_tu tu_main.cpp tu_a.cpp tu_b.cpp)

# Every header must compile on its own: one translation unit per header.
foreach(header tracker buffered_tracker report reason_enum snapshot version detail_utf8 detail_format detail_simd_count)
  add_library(whynot_header_${header} OBJECT header_${header}.cpp)
  target_link_libraries(whynot_header_${header} PRIVATE whynot::whynot)
  whynot_configure_target(whynot_header_${header})
endforeach()

# The allocation detector replaces global operator new; sanitizers interpose it too.
if(NOT WHYNOT_ENABLE_SANITIZERS)
  whynot_add_test(alloc alloc.cpp)
endif()

# JSON is validated by a real parser; skipped (and reported) when Python is missing.
add_test(NAME report_json_write COMMAND report --write-json ${CMAKE_CURRENT_BINARY_DIR}/report.json)
set_tests_properties(report_json_write PROPERTIES FIXTURES_SETUP json_file)
if(Python3_Interpreter_FOUND)
  add_test(NAME report_json_parse COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/check_json.py
                                          ${CMAKE_CURRENT_BINARY_DIR}/report.json)
  set_tests_properties(report_json_parse PROPERTIES FIXTURES_REQUIRED json_file)
else()
  message(WARNING "Python3 not found: report_json_parse test skipped")
endif()
