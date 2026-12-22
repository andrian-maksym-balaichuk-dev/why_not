add_executable(whynot_bench WhynotBenchmark.cpp)
target_link_libraries(whynot_bench PRIVATE whynot::whynot)
whynot_configure_target(whynot_bench)
if(MSVC)
  target_compile_definitions(whynot_bench PRIVATE _CRT_SECURE_NO_WARNINGS) # getenv for the CPU name
endif()
# Recorded in the output so a result carries its flags. The benchmark is meant for Release.
string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_RELEASE} -std=c++${WHYNOT_CXX_STANDARD}" WHYNOT_BENCH_FLAGS)
target_compile_definitions(whynot_bench PRIVATE "WHYNOT_BENCH_FLAGS=\"${WHYNOT_BENCH_FLAGS}\"")

add_executable(whynot_bulk_bench WhynotBulkBenchmark.cpp)
target_link_libraries(whynot_bulk_bench PRIVATE whynot::whynot)
whynot_configure_target(whynot_bulk_bench)

add_executable(whynot_extra_bench WhynotExtraBenchmark.cpp)
target_link_libraries(whynot_extra_bench PRIVATE whynot::whynot)
whynot_configure_target(whynot_extra_bench)
find_package(Threads REQUIRED)
target_link_libraries(whynot_extra_bench PRIVATE Threads::Threads)

# Checksum/histogram equivalence only; timing is never pass/fail.
if(WHYNOT_BUILD_TESTS AND BUILD_TESTING)
  add_test(NAME bench_smoke COMMAND whynot_bench --smoke --seed 1 --csv ${CMAKE_CURRENT_BINARY_DIR}/smoke.csv)
endif()

add_custom_target(
  whynot_run_benchmarks COMMAND whynot_bench --csv ${CMAKE_CURRENT_BINARY_DIR}/whynot_bench.csv
  DEPENDS whynot_bench
)
