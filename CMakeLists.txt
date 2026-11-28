# COMP 428/6281 Assignment 3 -- CMake build (an alternative to the Makefile).
#
# The Makefile and this file build the same programs into the same place
# (bin/sequential, bin/broadcast, bin/pipelined, bin/unit_tests), so every
# script (tests/mpi_smoke.sh, cluster/run_apini.sh, speed/*) works with either.
# Use whichever you have: apini has no cmake, so `make` is the default there.
#
#   CLion: File > Open > this folder (CLion reads this file; the Debug profile
#          builds with -O0 -g, ready for the debugger)
#
#   Terminal:
#     cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
#     cmake --build build-cmake -j
#     ctest --test-dir build-cmake --output-on-failure   # unit tests + MPI smoke test
#
# Google Test: taken from third_party/googletest if present
# (bash scripts/get_googletest.sh), else downloaded at configure time.
cmake_minimum_required(VERSION 3.16)
project(floyd_template LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug, Release or RelWithDebInfo" FORCE)
endif()
# Like ARCH in the Makefile; keep it empty on clusters with mixed CPU models.
set(ARCH "" CACHE STRING "extra architecture flags, e.g. -march=native (not on clusters)")

find_package(MPI REQUIRED COMPONENTS CXX)

# Programs go to <project>/bin, where the scripts expect them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
foreach(cfg Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER ${cfg} CFG)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CFG} ${CMAKE_SOURCE_DIR}/bin)
endforeach()

add_library(floyd_lib STATIC
    src/common.cpp
    src/sequential_floyd.cpp
    src/broadcast_floyd.cpp
    src/pipelined_floyd.cpp)
target_include_directories(floyd_lib PUBLIC include)
target_link_libraries(floyd_lib PUBLIC MPI::MPI_CXX)
target_compile_options(floyd_lib PUBLIC -Wall -Wextra -Wpedantic
    # Same optimisation as the Makefile, so timings do not depend on the build
    # tool: -O2 comes after CMake's -O3 in Release, and the last -O wins.
    $<$<CONFIG:Release,RelWithDebInfo>:-O2>)
if(ARCH)
    separate_arguments(ARCH_FLAGS UNIX_COMMAND "${ARCH}")
    target_compile_options(floyd_lib PUBLIC ${ARCH_FLAGS})
endif()

foreach(prog sequential broadcast pipelined)
    add_executable(${prog} apps/${prog}_main.cpp)
    target_link_libraries(${prog} PRIVATE floyd_lib)
endforeach()

# ---- tests -------------------------------------------------------------------
enable_testing()
set(GTEST_DIR ${CMAKE_SOURCE_DIR}/third_party/googletest)
if(EXISTS ${GTEST_DIR}/CMakeLists.txt)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory(${GTEST_DIR} ${CMAKE_BINARY_DIR}/googletest EXCLUDE_FROM_ALL)
else()
    message(STATUS "third_party/googletest not found: downloading Google Test 1.14.0")
    include(FetchContent)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.tar.gz
        URL_HASH SHA256=8ad598c73ad796e0d8280b082cebd82a630d73e73cd3c70057938a6501bba5d7)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
add_executable(unit_tests ${TEST_SOURCES})
target_link_libraries(unit_tests PRIVATE floyd_lib GTest::gtest_main)

# One CTest test per Google Test case (CLion shows them in its test runner).
include(GoogleTest)
gtest_discover_tests(unit_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

# The MPI smoke test, the same script as `make smoke`.
find_program(BASH bash REQUIRED)
add_test(NAME mpi_smoke COMMAND ${BASH} tests/mpi_smoke.sh WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(mpi_smoke PROPERTIES
    ENVIRONMENT "MPIRUN=${MPIEXEC_EXECUTABLE}"
    TIMEOUT 1800)
