## @file cli_test.cmake
# @brief Exercise the DE converters and readers on a three-record ephemeris.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)
file(MAKE_DIRECTORY "${work}/source" "${work}/roundtrip")

function(run expected tool)
  execute_process(COMMAND "${tool_dir}/${tool}" ${ARGN}
    WORKING_DIRECTORY "${work}" RESULT_VARIABLE rc
    OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
  if(NOT "${rc}" STREQUAL "${expected}")
    message(FATAL_ERROR "${tool} ${ARGN} returned ${rc}, expected ${expected}\n${error}\n${output}")
  endif()
  set(result "${output}" PARENT_SCOPE)
endfunction()

# Each body has 20 coefficients per axis. Mercury is fixed at (1, 0, 0) AU.
file(WRITE "${work}/source/header.440" [=[
KSIZE= 724    NCOEFF= 362

GROUP   1010

JPL Planetary Ephemeris DE440/LE440
Start Epoch: synthetic
Final Epoch: synthetic

GROUP   1030

 2451536.5 2451632.5 32.0

GROUP   1040

 5
  EMRAT   AU      DENUM   MA0002   MA0001

GROUP   1041

 5
 8.130056D+01  1.495978707D+08  0.440D+03
 2.0D-12  1.0D-12

GROUP   1050

     3    63   123     0   183     0     0     0     0   243   303     0     0
    20    20    20     0    20     0     0     0     0    20    20     0     0
     1     1     1     0     1     0     0     0     0     1     1     0     0

GROUP   1070

]=])
# The Moon's x series starts in word 243. T1 and T2 exercise both derivatives.
string(REPEAT " 0D+00 0D+00 0D+00\n" 79 before)
string(REPEAT " 0D+00 0D+00 0D+00\n" 39 after)
set(coefficients "${before} 0D+00 0D+00 -1049680D+00\n 1244160D+00 -1399680D+00 0D+00\n${after}")
file(WRITE "${work}/source/ascp02000.440"
  "     1   362\n 2451536.5 2451568.5 1.495978707D+08\n${coefficients}"
  "     2   362\n 2451568.5 2451600.5 1.495978707D+08\n${coefficients}"
  "     3   362\n 2451600.5 2451632.5 1.495978707D+08\n${coefficients}")
run(0 asc2eph source -d440 -okernel.440)
run(0 jpl_eph_info kernel.440)
if(NOT result MATCHES "range: 2451536.5 \\.\\. 2451632.5")
  message(FATAL_ERROR "Incorrect or rounded coverage: ${result}")
endif()
run(0 jpl_eph_state kernel.440 2451545.0 mercury ssb)
if(NOT result STREQUAL "position_m 149597870700 0 0\nvelocity_mps 0 0 0\n")
  message(FATAL_ERROR "Unexpected Mercury state: ${result}")
endif()
run(0 jpl_eph_state kernel.440 2451545.0 1 12 acceleration)
if(NOT result STREQUAL "position_m 149597870700 0 0\nvelocity_mps 0 0 0\nacceleration_mps2 0 0 0\n")
  message(FATAL_ERROR "Unexpected Mercury derivatives: ${result}")
endif()
# At the midpoint x=0, T2=-1, dT1/dx=1, d²T2/dx²=4, and dx/dt=1/(16 days).
run(0 jpl_eph_state kernel.440 2451552.5 moon earth acceleration)
string(REGEX MATCH "^position_m 350000000 0 0\nvelocity_mps 900 0 0\nacceleration_mps2 (-[0-9.]+) 0 0\n$"
  lunar "${result}")
if(NOT lunar OR CMAKE_MATCH_1 LESS -0.002929687500001 OR CMAKE_MATCH_1 GREATER -0.002929687499999)
  message(FATAL_ERROR "Incorrect lunar state or SI scaling: ${result}")
endif()
run(0 jpl_eph_state kernel.440 2451545.0 ssb mercury position)
if(NOT result STREQUAL "position_m -149597870700 0 0\n")
  message(FATAL_ERROR "Unexpected position-only result: ${result}")
endif()
run(1 jpl_eph_state kernel.440 2451545.0 mars ssb)
run(1 jpl_eph_state kernel.440 2450000.0 mercury ssb)
run(2 jpl_eph_state kernel.440 2451545.0xyz 1 12)
run(2 jpl_eph_state kernel.440 nan 1 12)
run(2 jpl_eph_state kernel.440 2451545.0 1 12 2)
run(2 jpl_eph_state kernel.440 2451545.0 1x 12)
run(2 jpl_eph_state kernel.440 2451545.0 14 12)
run(2 jpl_eph_state kernel.440 2451545.0 0 0)
run(2 sub_eph kernel.440 invalid.440 2000 2001xyz)
run(2 eph2asc kernel.440 2001 2000)
run(2 asc2eph source -d440 -r2000,bad -oinvalid.440)
run(1 masses kernel.440)
run(0 dump_eph kernel.440)
if(NOT result MATCHES "ncon: 5")
  message(FATAL_ERROR "Wrong number of constants: ${result}")
endif()
file(WRITE "${work}/names.txt" "       1 Ceres\n       2 Pallas\n")
run(0 make_mu kernel.440 names.txt)
if(NOT result MATCHES "Ceres\n[^\n]*Pallas")
  message(FATAL_ERROR "Expected asteroid names in numeric order: ${result}")
endif()
run(1 make_mu kernel.440 missing.txt)
run(1 make_mu kernel.440 names.txt missing.txt)

# Exercise native paths through temporary output, validation, reopening, and record reads.
file(MAKE_DIRECTORY "${work}/Lunar orbit 45°")
set(lunar_path "Lunar orbit 45°/DE440 ± 1 year.bin")
run(0 sub_eph kernel.440 "${lunar_path}" 1999 2001)
run(0 jpl_eph_state "${lunar_path}" 2451552.5 moon earth)
if(NOT result STREQUAL "position_m 350000000 0 0\nvelocity_mps 900 0 0\n")
  message(FATAL_ERROR "Unexpected lunar state after extraction: ${result}")
endif()
run(0 eph2asc "${lunar_path}" 2000 2000.2)
file(COPY "${work}/source/header.440" DESTINATION "${work}/roundtrip")
file(WRITE "${work}/roundtrip/ascp02000.440" "${result}")
run(0 asc2eph roundtrip -d440 -orestored.440)
# Mercury now has two sets of 10 terms. The record size is unchanged.
file(READ "${work}/source/header.440" header)
string(REPLACE "    20    20    20" "    10    20    20" layout "${header}")
string(REPLACE "     1     1     1" "     2     1     1" layout "${layout}")
file(WRITE "${work}/roundtrip/alternate.hdr" "${layout}")
run(0 asc2eph roundtrip -d440 -halternate.hdr -oalternate.440)
run(1 merge_de mismatch.440 kernel.440 alternate.440)
file(SHA256 "${work}/kernel.440" reference)
run(1 sub_eph kernel.440 kernel.440 2000 2000.05)
file(SHA256 "${work}/kernel.440" after)
if(NOT after STREQUAL reference)
  message(FATAL_ERROR "Sub-ephemeris extraction overwrote its input")
endif()

# A local byte range yields both headers and two whole records. The third is missing.
set(local_path "${work}/kernel.440")
if(WIN32)
  string(PREPEND local_path "/")
endif()
string(REPLACE "%" "%25" local_path "${local_path}")
string(REPLACE "#" "%23" local_path "${local_path}")
string(REPLACE "?" "%3F" local_path "${local_path}")
string(REPLACE " " "%20" local_path "${local_path}")
file(DOWNLOAD "file://${local_path}" "${work}/short.440" RANGE_END 11583)
file(SIZE "${work}/short.440" size)
if(NOT size EQUAL 11584)
  message(FATAL_ERROR "Cannot prepare the partial kernel")
endif()
run(0 sub_eph short.440 first.440 2000 2000.05)
# Fill the missing record with a duplicate whose dates are wrong.
file(DOWNLOAD "file://${local_path}" "${work}/duplicate.bin" RANGE_START 5792 RANGE_END 8687)
execute_process(COMMAND "${CMAKE_COMMAND}" -E cat short.440 duplicate.bin
  WORKING_DIRECTORY "${work}" OUTPUT_FILE "${work}/invalid.440" COMMAND_ERROR_IS_FATAL ANY)
file(SIZE "${work}/invalid.440" size)
if(NOT size EQUAL 14480)
  message(FATAL_ERROR "Cannot prepare the invalid record")
endif()
foreach(input IN ITEMS short.440 invalid.440)
  run(1 sub_eph "${input}" restored.440 2000 2000.2)
  run(1 eph2asc "${input}" 2000 2000.2)
  file(SHA256 "${work}/restored.440" after)
  if(NOT after STREQUAL reference OR EXISTS "${work}/restored.440.partial")
    message(FATAL_ERROR "Extraction from ${input} damaged its destination or left a partial file")
  endif()
endforeach()
run(0 sub_eph kernel.440 last.440 2000.08 2000.2)
run(0 merge_de merged.440 last.440 first.440)
run(0 merge_de nested.440 kernel.440 first.440)
run(0 sub_eph kernel.440 third.440 2000.16 2000.2)
run(1 merge_de gap.440 first.440 third.440)
run(1 merge_de kernel.440 first.440 kernel.440)
file(SHA256 "${work}/kernel.440" reference)
foreach(name IN ITEMS restored merged nested)
  file(SHA256 "${work}/${name}.440" actual)
  if(NOT actual STREQUAL reference)
    message(FATAL_ERROR "${name}.440 differs from the original")
  endif()
endforeach()
file(WRITE "${work}/roundtrip/ascp02000.440" "     1   362\n 2451536.5 2451568.5 0D+00\n")
run(1 asc2eph roundtrip -d440 -oerror.440)

# A failed conversion must leave a previously valid output unchanged.
file(WRITE "${work}/roundtrip/ascp02000.440"
  "     1   362\n 2451536.5 2451568.5 1.495978707D+08\n${coefficients}"
  "     2   362\n 2451568.5 2451600.5 1.495978707D+08\n")
run(1 asc2eph roundtrip -d440 -orestored.440)
file(SHA256 "${work}/restored.440" after)
if(NOT after STREQUAL reference)
  message(FATAL_ERROR "Failed conversion overwrote the existing kernel")
endif()
