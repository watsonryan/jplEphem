## @file verify_de440.cmake
# @brief Verify the exact DE440 inputs and require a complete JPL comparison.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)

function(check_input variable expected)
  file(SHA256 "$ENV{${variable}}" actual)
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "DE440 input ${variable} failed SHA-256 verification")
  endif()
endfunction()

check_input(JPL_EPH_TEST_EPH 29915576d0a6555766b99485ac3056ee415e86df4fce282611c31afb329ad062)
check_input(JPL_EPH_TESTPO 45084a7f406b8e41032e7d99dd8042d4df97a9f752a68c06d1a27af16693429f)

# Compare the full outputs with independently generated JPL Fortran results.
# Recreate these two digests with tests/reference/de440.py.
set(rows "${CMAKE_CURRENT_BINARY_DIR}/de440-rows.hex")
set(boundaries "${CMAKE_CURRENT_BINARY_DIR}/de440-boundaries.hex")
execute_process(COMMAND "${driver}" --de440 "${rows}" "${boundaries}"
  OUTPUT_VARIABLE report COMMAND_ERROR_IS_FATAL ANY)
if(NOT report MATCHES "(^|\n)13201 reference rows passed([.\r\n ]|$)")
  message(FATAL_ERROR "Expected all 13,201 DE440 rows. Driver reported ${report}")
endif()
message(STATUS "${report}")

file(SHA256 "${rows}" row_hash)
file(SHA256 "${boundaries}" boundary_hash)
if(NOT row_hash STREQUAL "01c864d146e0d373472d8265551959ab04fa8a6c2d3f75375583a381e52d6411")
  message(SEND_ERROR "DE440 testpo coordinates differ from JPL PLEPH. See ${rows}")
endif()
if(NOT boundary_hash STREQUAL "ab7aecef07d41644d81f63da4cee0a976dcab2139167a807f0d2cac15808bede")
  message(SEND_ERROR "Sun or Moon states differ from JPL DPLEPH at a record boundary. See ${boundaries}")
endif()
