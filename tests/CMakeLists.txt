# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# The library that only the tests use, as its one header, fetched once into the build folder
# and held to a checksum.
set(third_party ${CMAKE_CURRENT_BINARY_DIR}/third_party)

if(NOT EXISTS ${third_party}/doctest/doctest.h)
  file(
    DOWNLOAD https://github.com/doctest/doctest/releases/download/v2.4.12/doctest.h
    ${third_party}/doctest/doctest.h
    EXPECTED_HASH SHA256=2a31654ead2a6e5ef93086ca97659b701710c80275207b3bdb12676c012daceb
    TLS_VERIFY ON)
endif()

add_executable(
  neurotrader_sdk_tests
  main.cpp
  algorithm.cpp
  decimal.cpp
  frames.cpp
  indicators.cpp
  parameters.cpp
  plugin.cpp
  program.cpp
  rules.cpp
  rules_reference.cpp
  schedule.cpp
  server.cpp
  slots.cpp
  trading.cpp)
target_link_libraries(neurotrader_sdk_tests PRIVATE neurotrader::sdk)
target_include_directories(neurotrader_sdk_tests SYSTEM PRIVATE ${third_party})
# The tests of the server are its client, with the library the server is made of.
target_include_directories(neurotrader_sdk_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(neurotrader_sdk_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/src/third_party)
if(MSVC)
  set_source_files_properties(server.cpp PROPERTIES COMPILE_OPTIONS /bigobj)
endif()
target_compile_definitions(
  neurotrader_sdk_tests PRIVATE NEUROTRADER_SDK_FRAMES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/frames")
# What a plugin has to report as the version of the SDK.
target_compile_definitions(neurotrader_sdk_tests
                           PRIVATE NEUROTRADER_SDK_VERSION="${NEUROTRADER_SDK_VERSION}")

# The test program plays a plugin: `plugin.cpp` exports the six functions and calls them.
target_compile_definitions(neurotrader_sdk_tests PRIVATE NEUROTRADER_PLUGIN_NAME="sdk-tests")
neurotrader_plugin_settings(neurotrader_sdk_tests)
neurotrader_sdk_warnings(neurotrader_sdk_tests)

add_test(NAME neurotrader_sdk_tests COMMAND neurotrader_sdk_tests)

# The example plugin, held to what `neurotrader_add_plugin` promises of every plugin. Windows
# shows nothing of a library that it is not told to show, so there is nothing to hold it to.
if(TARGET crossover AND NOT WIN32 AND CMAKE_NM)
  add_test(
    NAME plugin_exports
    COMMAND
      ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DOBJDUMP=${CMAKE_OBJDUMP}
      -DSYSTEM=${CMAKE_SYSTEM_NAME} -DPLUGIN=$<TARGET_FILE:crossover> -P
      ${CMAKE_CURRENT_SOURCE_DIR}/exports.cmake)
endif()
