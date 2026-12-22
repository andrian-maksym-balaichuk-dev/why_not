cmake_minimum_required(VERSION 3.20)


project(
  whynot
  VERSION 0.1.0
  DESCRIPTION "Header-only rejection counter: which rule rejected each candidate."
  LANGUAGES CXX
)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(WHYNOT_TOP_LEVEL ON)
else()
  set(WHYNOT_TOP_LEVEL OFF)
endif()

# Extras are off for downstream users who add_subdirectory this project.
option(BUILD_TESTING "Enable testing for this project." ${WHYNOT_TOP_LEVEL})
option(WHYNOT_BUILD_TESTS "Build the whynot test suite." OFF)
option(WHYNOT_BUILD_EXAMPLES "Build the whynot examples." OFF)
option(WHYNOT_BUILD_BENCHMARKS "Build the whynot benchmark (opt-in, never pass/fail)." OFF)
option(WHYNOT_WARNINGS_AS_ERRORS "Treat warnings as errors in whynot's own targets." OFF)
option(WHYNOT_ENABLE_SANITIZERS "Build with AddressSanitizer and UBSan." OFF)
option(WHYNOT_ENABLE_CLANG_TIDY "Run clang-tidy on whynot's own targets." OFF)
option(WHYNOT_ENABLE_COVERAGE "Coverage flags (Clang only)." OFF)
set(WHYNOT_CXX_STANDARD 23 CACHE STRING "C++ standard for whynot's own targets (17, 20 or 23).")

include(GNUInstallDirs)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(ProjectOptions)

add_library(whynot INTERFACE)
add_library(whynot::whynot ALIAS whynot)
target_compile_features(whynot INTERFACE cxx_std_17)
target_include_directories(
  whynot INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                   $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

include(Install)

if(WHYNOT_BUILD_TESTS AND BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()

if(WHYNOT_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

if(WHYNOT_BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()
