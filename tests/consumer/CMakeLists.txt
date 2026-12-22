cmake_minimum_required(VERSION 3.20)
project(whynot_consumer LANGUAGES CXX)

find_package(whynot CONFIG REQUIRED)

enable_testing()
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE whynot::whynot)
add_test(NAME consumer COMMAND consumer)
