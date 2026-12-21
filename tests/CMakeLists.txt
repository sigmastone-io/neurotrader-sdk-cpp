# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# The two libraries that only the tests use, each as its one header, fetched once into the
# build folder and held to a checksum.
set(third_party ${CMAKE_CURRENT_BINARY_DIR}/third_party)

if(NOT EXISTS ${third_party}/doctest/doctest.h)
  file(
    DOWNLOAD https://github.com/doctest/doctest/releases/download/v2.4.12/doctest.h
    ${third_party}/doctest/doctest.h
    EXPECTED_HASH SHA256=2a31654ead2a6e5ef93086ca97659b701710c80275207b3bdb12676c012daceb
    TLS_VERIFY ON)
endif()

if(NOT EXISTS ${third_party}/nlohmann/json.hpp)
  file(
    DOWNLOAD https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp
    ${third_party}/nlohmann/json.hpp
    EXPECTED_HASH SHA256=aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63
    TLS_VERIFY ON)
endif()

add_executable(neurotrader_sdk_tests main.cpp frames.cpp)
target_link_libraries(neurotrader_sdk_tests PRIVATE neurotrader::sdk)
target_include_directories(neurotrader_sdk_tests SYSTEM PRIVATE ${third_party})
target_compile_definitions(
  neurotrader_sdk_tests PRIVATE NEUROTRADER_SDK_FRAMES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/frames")

if(MSVC)
  target_compile_options(neurotrader_sdk_tests PRIVATE /W4 /permissive- /utf-8)
  if(NEUROTRADER_SDK_WARNINGS_AS_ERRORS)
    target_compile_options(neurotrader_sdk_tests PRIVATE /WX)
  endif()
else()
  target_compile_options(neurotrader_sdk_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
  if(NEUROTRADER_SDK_WARNINGS_AS_ERRORS)
    target_compile_options(neurotrader_sdk_tests PRIVATE -Werror)
  endif()
endif()

add_test(NAME neurotrader_sdk_tests COMMAND neurotrader_sdk_tests)
