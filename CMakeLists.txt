## @file CMakeLists.txt
# @brief Build the C++23 ephemeris reader and optional development targets.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)
project(jpl_eph VERSION 0.3.0 LANGUAGES CXX)

option(JPL_EPH_BUILD_TESTS "Build offline tests and the JPL reference driver" ${PROJECT_IS_TOP_LEVEL})
option(JPL_EPH_BUILD_TOOLS "Build command-line tools" ${PROJECT_IS_TOP_LEVEL})
option(JPL_EPH_BUILD_EXAMPLES "Build the Earth-Moon example" ${PROJECT_IS_TOP_LEVEL})
option(JPL_EPH_INSTALL "Install the library, headers and CMake package" ${PROJECT_IS_TOP_LEVEL})
option(JPL_EPH_BUILD_DOCS "Check and build the public Doxygen reference" OFF)
option(JPL_EPH_BUILD_BENCHMARKS "Build the interpolation benchmark" OFF)
option(JPL_EPH_REQUIRE_DATA "Require a DE ephemeris and matching testpo reference file" OFF)
option(JPL_EPH_VERIFY_DE440 "Check the full DE440 data and match JPL Fortran results bit for bit" OFF)
option(JPL_EPH_BUILD_CHECKS "Add clang-format and clang-tidy check targets" OFF)
option(JPL_EPH_WERROR "Treat compiler warnings as errors" OFF)
option(JPL_EPH_STRICT_FP "Disable fast math and floating-point contraction" ON)
set(JPL_EPH_SANITIZER "" CACHE STRING "Optional sanitizer for tests and tools")
set_property(CACHE JPL_EPH_SANITIZER PROPERTY STRINGS "" address undefined address,undefined thread)
if((JPL_EPH_REQUIRE_DATA OR JPL_EPH_VERIFY_DE440) AND NOT JPL_EPH_BUILD_TESTS)
  message(FATAL_ERROR "Reference checks require JPL_EPH_BUILD_TESTS")
endif()
if(JPL_EPH_BUILD_CHECKS)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

include(cmake/CompilerWarnings.cmake)
include(CheckCXXSourceCompiles)
function(jpl_eph_check_toolchain)
  set(CMAKE_CXX_STANDARD 23)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  check_cxx_source_compiles([=[
    #include <expected>
    int main() { std::expected<int, int> result = 0; return *result; }
  ]=] JPL_EPH_HAS_STD_EXPECTED)
  if(NOT JPL_EPH_HAS_STD_EXPECTED)
    message(FATAL_ERROR "jpl_eph requires a C++23 compiler and standard library with std::expected")
  endif()
endfunction()
jpl_eph_check_toolchain()

add_library(jpl_eph
  src/binary_reader.cpp
  src/chebyshev.cpp
  src/file_format.cpp
  src/jpl_eph.cpp)
add_library(jpl::eph ALIAS jpl_eph)
set_target_properties(jpl_eph PROPERTIES EXPORT_NAME eph VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR} WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_compile_features(jpl_eph PUBLIC cxx_std_23)
target_sources(jpl_eph PUBLIC FILE_SET HEADERS BASE_DIRS include FILES
  include/jpl_eph/jpl_eph.hpp)
jpl_eph_configure_target(jpl_eph)

function(jpl_eph_program target)
  add_executable(${target} ${ARGN})
  target_link_libraries(${target} PRIVATE jpl::eph)
  jpl_eph_configure_target(${target})
endfunction()

if(JPL_EPH_BUILD_TOOLS)
  foreach(tool IN ITEMS jpl_eph_info dump_eph jpl_eph_state sub_eph merge_de asc2eph eph2asc masses make_mu)
    jpl_eph_program(${tool} apps/${tool}_main.cpp)
  endforeach()
  foreach(tool IN ITEMS asc2eph eph2asc merge_de sub_eph)
    target_include_directories(${tool} PRIVATE src)
  endforeach()
endif()
if(JPL_EPH_BUILD_EXAMPLES)
  jpl_eph_program(jpl_eph_example examples/earth_moon.cpp)
endif()
if(JPL_EPH_BUILD_BENCHMARKS)
  jpl_eph_program(jpl_eph_benchmark benchmarks/ephemeris.cpp)
endif()

if(JPL_EPH_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)
  set(jpl_eph_config_dir "${CMAKE_INSTALL_LIBDIR}/cmake/jpl_eph")
  install(TARGETS jpl_eph EXPORT jpl_ephTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    FILE_SET HEADERS DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
  install(FILES LICENSE NOTICE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/jpl_eph")
  configure_package_config_file(cmake/jpl_ephConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/jpl_ephConfig.cmake"
    INSTALL_DESTINATION "${jpl_eph_config_dir}")
  write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/jpl_ephConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
  install(EXPORT jpl_ephTargets NAMESPACE jpl:: DESTINATION "${jpl_eph_config_dir}")
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/jpl_ephConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/jpl_ephConfigVersion.cmake" DESTINATION "${jpl_eph_config_dir}")
endif()

if(JPL_EPH_BUILD_TESTS)
  include(cmake/tests.cmake)
endif()
if(JPL_EPH_BUILD_DOCS)
  find_package(Doxygen 1.9.4 REQUIRED)
  configure_file(docs/Doxyfile.in Doxyfile @ONLY)
  add_custom_target(jpl_eph_docs COMMAND Doxygen::doxygen "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
    COMMENT "Check the public C++ reference" VERBATIM)
  enable_testing()
  add_test(NAME jpl_eph_docs COMMAND Doxygen::doxygen "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile")
endif()
if(JPL_EPH_BUILD_CHECKS)
  include(cmake/quality.cmake)
endif()
