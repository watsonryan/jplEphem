## @file CMakeLists.txt
# @brief Check the public target from a separate C++23 application.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)
project(jpl_eph_consumer LANGUAGES CXX)

# Verify that the library publishes its own minimum C++ standard.
set(CMAKE_CXX_STANDARD 17)
if(JPL_EPH_SOURCE)
  add_subdirectory("${JPL_EPH_SOURCE}" ephemeris)
  if(JPL_EPH_BUILD_TOOLS OR JPL_EPH_BUILD_TESTS OR JPL_EPH_BUILD_EXAMPLES OR JPL_EPH_INSTALL)
    message(FATAL_ERROR "Embedding jpl_eph enabled unrelated development or install targets")
  endif()
else()
  # The public batch return type changed in 0.3. Keep 0.2 callers on their own ABI.
  find_package(jpl_eph 0.2 CONFIG QUIET PATHS "${JPL_EPH_PREFIX}" NO_DEFAULT_PATH)
  if(jpl_eph_FOUND)
    message(FATAL_ERROR "A 0.2 caller would load an incompatible batch API")
  endif()
  find_package(jpl_eph 0.3 CONFIG REQUIRED PATHS "${JPL_EPH_PREFIX}" NO_DEFAULT_PATH)
endif()

enable_testing()
add_executable(cxx_client client.cpp)
target_link_libraries(cxx_client PRIVATE jpl::eph)
add_test(NAME cxx_client COMMAND cxx_client)
