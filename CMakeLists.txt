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

include(cmake/CompilerWarnings.cmake)

add_library(jpl_eph STATIC
  src/jpl_eph.cpp
  src/jpl_eph_c.cpp
)
add_library(jpl::eph ALIAS jpl_eph)

target_include_directories(jpl_eph
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

jpl_eph_set_warnings(jpl_eph ${JPL_EPH_WERROR})

if(JPL_EPH_BUILD_TOOLS)
  add_executable(jpl_eph_info apps/jpl_eph_info_main.cpp)
  target_link_libraries(jpl_eph_info PRIVATE jpl_eph)
  jpl_eph_set_warnings(jpl_eph_info ${JPL_EPH_WERROR})
endif()

if(JPL_EPH_BUILD_TESTS)
  include(cmake/CPM.cmake)
  CPMAddPackage(
    NAME GTest
    GITHUB_REPOSITORY google/googletest
    VERSION 1.14.0
    OPTIONS "INSTALL_GTEST OFF"
  )
  enable_testing()
  add_executable(jpl_eph_smoke_test tests/smoke_test.cpp)
  target_link_libraries(jpl_eph_smoke_test PRIVATE jpl_eph GTest::gtest_main)
  jpl_eph_set_warnings(jpl_eph_smoke_test ${JPL_EPH_WERROR})
  include(GoogleTest)
  gtest_discover_tests(jpl_eph_smoke_test)
endif()
