# Author: waston
# SPDX-License-Identifier: GPL-3.0-or-later
# Top-level build configuration for jpl_eph C++20 port.

cmake_minimum_required(VERSION 3.23)
project(jpl_eph VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(JPL_EPH_BUILD_TESTS "Build tests" ON)
option(JPL_EPH_BUILD_TOOLS "Build CLI tools" ON)
option(JPL_EPH_WERROR "Treat warnings as errors" OFF)
option(JPL_EPH_FETCH_DEPS "Allow CMake to fetch dependencies from network" OFF)

include(cmake/CompilerWarnings.cmake)

add_library(jpl_eph STATIC
  src/binary_reader.cpp
  src/chebyshev.cpp
  src/file_format.cpp
  src/jpl_eph.cpp
  src/jpl_eph_c.cpp
)
add_library(jpl::eph ALIAS jpl_eph)

target_include_directories(jpl_eph
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

jpl_eph_set_warnings(jpl_eph ${JPL_EPH_WERROR})

if(JPL_EPH_BUILD_TOOLS)
  add_executable(jpl_eph_info apps/jpl_eph_info_main.cpp)
  add_executable(dump_eph apps/dump_eph_main.cpp)
  add_executable(testeph apps/testeph_main.cpp)
  add_executable(sub_eph apps/sub_eph_main.cpp)
  add_executable(merge_de apps/merge_de_main.cpp)
  add_executable(asc2eph apps/asc2eph_main.cpp apps/fast_strtod.cpp)
  add_executable(eph2asc apps/eph2asc_main.cpp)
  add_executable(masses apps/masses_main.cpp)
  add_executable(make_mu apps/make_mu_main.cpp)
  target_link_libraries(jpl_eph_info PRIVATE jpl_eph)
  target_link_libraries(dump_eph PRIVATE jpl_eph)
  target_link_libraries(testeph PRIVATE jpl_eph)
  target_link_libraries(sub_eph PRIVATE jpl_eph)
  target_link_libraries(merge_de PRIVATE jpl_eph)
  target_link_libraries(asc2eph PRIVATE jpl_eph)
  target_link_libraries(eph2asc PRIVATE jpl_eph)
  target_link_libraries(masses PRIVATE jpl_eph)
  target_link_libraries(make_mu PRIVATE jpl_eph)
  jpl_eph_set_warnings(jpl_eph_info ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(dump_eph ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(testeph ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(sub_eph ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(merge_de ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(asc2eph ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(eph2asc ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(masses ${JPL_EPH_WERROR})
  jpl_eph_set_warnings(make_mu ${JPL_EPH_WERROR})
endif()

if(JPL_EPH_BUILD_TESTS)
  if(JPL_EPH_FETCH_DEPS)
    include(cmake/CPM.cmake)
    CPMAddPackage(
      NAME GTest
      GITHUB_REPOSITORY google/googletest
      VERSION 1.14.0
      OPTIONS "INSTALL_GTEST OFF"
    )
  else()
    find_package(GTest CONFIG QUIET)
  endif()

  if(TARGET GTest::gtest_main)
    enable_testing()
    add_executable(jpl_eph_smoke_test tests/smoke_test.cpp)
    add_executable(jpl_eph_chebyshev_test tests/chebyshev_test.cpp)
    target_link_libraries(jpl_eph_smoke_test PRIVATE jpl_eph GTest::gtest_main)
    target_link_libraries(jpl_eph_chebyshev_test PRIVATE jpl_eph GTest::gtest_main)
    target_include_directories(jpl_eph_chebyshev_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    jpl_eph_set_warnings(jpl_eph_smoke_test ${JPL_EPH_WERROR})
    jpl_eph_set_warnings(jpl_eph_chebyshev_test ${JPL_EPH_WERROR})
    include(GoogleTest)
    gtest_discover_tests(jpl_eph_smoke_test)
    gtest_discover_tests(jpl_eph_chebyshev_test)
    add_executable(jpl_eph_integration_real_data_test tests/integration_real_data_test.cpp)
    target_link_libraries(jpl_eph_integration_real_data_test PRIVATE jpl_eph GTest::gtest_main)
    jpl_eph_set_warnings(jpl_eph_integration_real_data_test ${JPL_EPH_WERROR})
    gtest_discover_tests(jpl_eph_integration_real_data_test)

    add_executable(jpl_eph_perf_benchmark tests/perf_pleph_benchmark.cpp)
    target_link_libraries(jpl_eph_perf_benchmark PRIVATE jpl_eph)
    jpl_eph_set_warnings(jpl_eph_perf_benchmark ${JPL_EPH_WERROR})
  else()
    message(WARNING "GTest not available. Set JPL_EPH_FETCH_DEPS=ON or install GTest to build tests.")
  endif()
endif()
