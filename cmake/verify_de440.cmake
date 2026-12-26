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

execute_process(COMMAND "${driver}" OUTPUT_VARIABLE report COMMAND_ERROR_IS_FATAL ANY)
if(NOT report MATCHES "(^|\n)13201 reference rows passed([.\r\n ]|$)")
  message(FATAL_ERROR "Expected all 13,201 DE440 rows. Driver reported ${report}")
endif()
message(STATUS "${report}")
