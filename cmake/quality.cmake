## @file quality.cmake
# @brief Check formatting and run static analysis on configured C++ targets.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later
if(NOT CMAKE_GENERATOR MATCHES "Ninja|Makefiles")
  message(FATAL_ERROR "JPL_EPH_BUILD_CHECKS requires a Ninja or Makefiles compilation database")
endif()
find_program(JPL_EPH_CLANG_FORMAT NAMES clang-format-23 clang-format REQUIRED)
find_program(JPL_EPH_CLANG_TIDY NAMES clang-tidy-23 clang-tidy REQUIRED)
execute_process(COMMAND "${JPL_EPH_CLANG_FORMAT}" --version
  OUTPUT_VARIABLE format_version COMMAND_ERROR_IS_FATAL ANY)
if(NOT format_version MATCHES "clang-format version 23[.]")
  message(FATAL_ERROR "Use clang-format 23 for consistent formatting. Found ${format_version}")
endif()

# Restrict analysis to files with a compile command in this build.
get_property(targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(units)
foreach(target IN LISTS targets)
  get_target_property(files "${target}" SOURCES)
  list(FILTER files INCLUDE REGEX "[.]cpp$")
  list(APPEND units ${files})
endforeach()
list(REMOVE_DUPLICATES units)
file(GLOB_RECURSE headers CONFIGURE_DEPENDS
  include/*.hpp src/*.hpp apps/*.hpp tests/*.hpp)

add_custom_target(jpl_eph_format
  COMMAND "${JPL_EPH_CLANG_FORMAT}" --dry-run --Werror
    ${units} ${headers} tests/consumer/client.cpp
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "Check C++ formatting" VERBATIM)
add_custom_target(jpl_eph_tidy
  COMMAND "${JPL_EPH_CLANG_TIDY}" --quiet -p "${CMAKE_BINARY_DIR}" ${units}
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "Analyze C++ source files with clang-tidy" VERBATIM)
