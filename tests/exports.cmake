# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# Holds a built plugin to what `neurotrader_add_plugin` promises: it shows the six functions of
# the boundary and nothing else, and on Linux it needs no C++ runtime beside it.
#
#   cmake -DNM=<nm> -DOBJDUMP=<objdump> -DSYSTEM=<Linux|Darwin> -DPLUGIN=<file> -P exports.cmake

if(SYSTEM STREQUAL "Darwin")
  set(flags -gU)
else()
  set(flags -D --defined-only)
endif()
execute_process(
  COMMAND ${NM} ${flags} ${PLUGIN}
  OUTPUT_VARIABLE listed
  RESULT_VARIABLE failed)
if(failed)
  message(FATAL_ERROR "${NM} could not read ${PLUGIN}")
endif()

string(REPLACE "\n" ";" lines "${listed}")
set(shown 0)
set(strangers "")
foreach(line IN LISTS lines)
  string(STRIP "${line}" line)
  if(line STREQUAL "")
    continue()
  endif()
  # The name is the last word of a line. macOS writes an underscore in front of it.
  string(REGEX REPLACE "^.* " "" symbol "${line}")
  if(symbol MATCHES "^_?nt_[a-z_]+$")
    math(EXPR shown "${shown} + 1")
  else()
    list(APPEND strangers ${symbol})
  endif()
endforeach()
if(strangers)
  message(FATAL_ERROR "The plugin shows more than the functions of the boundary: ${strangers}")
endif()
if(NOT shown EQUAL 6)
  message(FATAL_ERROR "The plugin shows ${shown} functions of the boundary, and not 6:\n${listed}")
endif()

if(SYSTEM STREQUAL "Linux" AND OBJDUMP)
  execute_process(
    COMMAND ${OBJDUMP} -p ${PLUGIN}
    OUTPUT_VARIABLE headers
    RESULT_VARIABLE failed)
  if(failed)
    message(FATAL_ERROR "${OBJDUMP} could not read ${PLUGIN}")
  endif()
  if(headers MATCHES "NEEDED +(libstdc\\+\\+|libgcc_s)[^\n]*")
    message(FATAL_ERROR "The plugin needs a C++ runtime beside it: ${CMAKE_MATCH_0}")
  endif()
endif()
