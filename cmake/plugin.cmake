# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# What a plugin and everything linked into it are compiled with.
#
# - The C++ runtime is linked statically, so that the library loads on a machine that has no
#   compiler installed, and beside a plugin built with another version of one.
# - Only the six functions of the boundary are visible from outside.
# - A multiplication and an addition are never fused into one instruction. A fused one rounds
#   once where the two round twice, so a backtest would give other numbers on a processor that
#   has the instruction than on one that has not.
function(neurotrader_plugin_settings target)
  set_target_properties(
    ${target}
    PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
               CXX_VISIBILITY_PRESET hidden
               VISIBILITY_INLINES_HIDDEN ON
               POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(${target} PRIVATE /utf-8 /fp:precise)
  else()
    target_compile_options(${target} PRIVATE -ffp-contract=off)
  endif()
endfunction()

# The warnings the SDK's own sources are held to.
function(neurotrader_sdk_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive-)
    if(NEUROTRADER_SDK_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    if(NEUROTRADER_SDK_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

# Makes a plugin: a dynamic library that the engine loads.
#
#   neurotrader_add_plugin(my_strategies crossover.cpp breakout.cpp)
#
# The name of the target is the name the engine files the plugin under.
function(neurotrader_add_plugin name)
  add_library(${name} MODULE ${ARGN})
  target_link_libraries(${name} PRIVATE neurotrader::sdk)
  target_compile_definitions(${name} PRIVATE NEUROTRADER_PLUGIN_NAME="${name}")
  neurotrader_plugin_settings(${name})
  # The file is named after the plugin on every system, without a "lib" in front, and ends as a
  # dynamic library of the system ends. CMake would end a module in ".so" on macOS.
  set_target_properties(${name} PROPERTIES PREFIX "" SUFFIX "${CMAKE_SHARED_LIBRARY_SUFFIX}")
  # The file is at the top of the build folder with every generator, so that the engine finds
  # the plugin of a linked project. The expression keeps a generator with more than one
  # configuration from adding a folder such as Release.
  set_target_properties(${name} PROPERTIES LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}>")
  # Nothing but the six functions is visible from outside, the linked-in runtime included:
  # two plugins in one process must each use their own.
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(
      ${name} PRIVATE -static-libstdc++ -static-libgcc
      "-Wl,--version-script=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/plugin.map")
    set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS
                                                ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/plugin.map)
  elseif(APPLE)
    target_link_options(
      ${name} PRIVATE
      "-Wl,-exported_symbols_list,${CMAKE_CURRENT_FUNCTION_LIST_DIR}/plugin.exports")
    set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS
                                                ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/plugin.exports)
  endif()
endfunction()

# Makes a program that serves an algorithm to the engine over the network, with `serve`.
#
#   neurotrader_add_program(my_strategy main.cpp)
#
# It is compiled as a plugin is, so that an algorithm gives the same numbers in both forms.
function(neurotrader_add_program name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE neurotrader::sdk)
  neurotrader_plugin_settings(${name})
endfunction()
