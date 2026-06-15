cmake_minimum_required(VERSION 3.10)
project(new_process LANGUAGES C CXX)


set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED True)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -pedantic")
set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -g")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()

find_package(GTest REQUIRED)
include(GoogleTest)

add_library(new_process_driver STATIC
	src/driver_internals.c
)
target_include_directories(new_process_driver PUBLIC include)

add_executable(new_process
	src/main.c
)
target_link_libraries(new_process PRIVATE new_process_driver)

add_executable(new_process_tests
	tests/test_fifo_gtest.cpp
)
target_link_libraries(new_process_tests PRIVATE new_process_driver GTest::gtest_main)

gtest_discover_tests(new_process_tests)
