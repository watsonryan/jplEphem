## @file package_consumer.cmake
# @brief Build and run a C++23 client against relocated and embedded targets.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)
set(root "@CMAKE_CURRENT_BINARY_DIR@/consumer-${mode}")
file(REMOVE_RECURSE "${root}")
set(args -G "@CMAKE_GENERATOR@" "-DCMAKE_CXX_COMPILER=@CMAKE_CXX_COMPILER@"
  "-DCMAKE_BUILD_TYPE=${config}" "-DBUILD_SHARED_LIBS=@BUILD_SHARED_LIBS@")
if(NOT "@CMAKE_GENERATOR_PLATFORM@" STREQUAL "")
  list(APPEND args -A "@CMAKE_GENERATOR_PLATFORM@")
endif()
if(NOT "@CMAKE_GENERATOR_TOOLSET@" STREQUAL "")
  list(APPEND args -T "@CMAKE_GENERATOR_TOOLSET@")
endif()
if(NOT "@CMAKE_TOOLCHAIN_FILE@" STREQUAL "")
  list(APPEND args "-DCMAKE_TOOLCHAIN_FILE=@CMAKE_TOOLCHAIN_FILE@")
endif()

if(mode STREQUAL "installed")
  execute_process(COMMAND "@CMAKE_COMMAND@" --install "@CMAKE_CURRENT_BINARY_DIR@"
    --config "${config}" --prefix "${root}/stage" COMMAND_ERROR_IS_FATAL ANY)
  set(prefix "${root}/relocated")
  file(RENAME "${root}/stage" "${prefix}")
  foreach(file IN ITEMS LICENSE NOTICE)
    file(SHA256 "@CMAKE_CURRENT_SOURCE_DIR@/${file}" expected)
    file(SHA256 "${prefix}/@CMAKE_INSTALL_DATADIR@/licenses/jpl_eph/${file}" actual)
    if(NOT expected STREQUAL actual)
      message(FATAL_ERROR "Installed ${file} differs from source")
    endif()
  endforeach()
  list(APPEND args "-DJPL_EPH_PREFIX=${prefix}")
elseif(mode STREQUAL "embedded")
  list(APPEND args "-DJPL_EPH_SOURCE=@CMAKE_CURRENT_SOURCE_DIR@")
else()
  message(FATAL_ERROR "Unknown consumer mode '${mode}'")
endif()

set(client "${root}/client")
execute_process(COMMAND "@CMAKE_COMMAND@" ${args} -S "@CMAKE_CURRENT_SOURCE_DIR@/tests/consumer"
  -B "${client}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "@CMAKE_COMMAND@" --build "${client}" --config "${config}" --parallel 2
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "@CMAKE_CTEST_COMMAND@" --test-dir "${client}" -C "${config}"
  --output-on-failure --no-tests=error COMMAND_ERROR_IS_FATAL ANY)
