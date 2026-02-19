# Author: waston
# SPDX-License-Identifier: GPL-3.0-or-later
# Shared warning setup.

function(jpl_eph_set_warnings target enable_werror)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
    if(enable_werror)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    if(enable_werror)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()
