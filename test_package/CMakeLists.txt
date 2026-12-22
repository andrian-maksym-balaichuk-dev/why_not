cmake_minimum_required(VERSION 3.20)
project(whynot_test_package LANGUAGES CXX)

find_package(whynot CONFIG REQUIRED)

add_executable(consumer ../tests/consumer/main.cpp)
target_link_libraries(consumer PRIVATE whynot::whynot)
