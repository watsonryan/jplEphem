## @file CompilerWarnings.cmake
# @brief Apply diagnostics, floating-point policy and instrumentation to project targets only.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later
function(jpl_eph_configure_target target)
  set_target_properties(${target} PROPERTIES
    CXX_EXTENSIONS OFF
    COMPILE_WARNING_AS_ERROR "${JPL_EPH_WERROR}")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive-)
    if(JPL_EPH_STRICT_FP)
      target_compile_options(${target} PRIVATE /fp:strict)
    endif()
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    if(JPL_EPH_STRICT_FP)
      target_compile_options(${target} PRIVATE -fno-fast-math -ffp-contract=off)
    endif()
  endif()

  if(JPL_EPH_SANITIZER STREQUAL "")
    return()
  endif()
  if(NOT JPL_EPH_SANITIZER MATCHES "^(address|undefined|address,undefined|thread)$")
    message(FATAL_ERROR "Unsupported JPL_EPH_SANITIZER '${JPL_EPH_SANITIZER}'")
  endif()
  if(MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    message(FATAL_ERROR "JPL_EPH_SANITIZER requires GCC or Clang with Unix-style flags")
  endif()
  target_compile_options(${target} PRIVATE "-fsanitize=${JPL_EPH_SANITIZER}" -fno-omit-frame-pointer)
  target_link_options(${target} PRIVATE "-fsanitize=${JPL_EPH_SANITIZER}")
  if(JPL_EPH_SANITIZER MATCHES "undefined")
    target_compile_options(${target} PRIVATE -fno-sanitize-recover=undefined)
  endif()
endfunction()
