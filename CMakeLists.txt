# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# 3.22 is what Ubuntu 22.04 installs, and nothing here may need a newer one.
cmake_minimum_required(VERSION 3.22)

project(
  neurotrader_sdk
  VERSION 0.1.0
  DESCRIPTION "The C++ SDK for Neurotrader algorithms"
  LANGUAGES CXX)

add_library(neurotrader_sdk INTERFACE)
add_library(neurotrader::sdk ALIAS neurotrader_sdk)
target_compile_features(neurotrader_sdk INTERFACE cxx_std_20)
target_include_directories(neurotrader_sdk
                           INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

# The tests and the formatting targets are for work on the SDK itself. A project that fetches
# the SDK gets the library and nothing else.
option(NEUROTRADER_SDK_BUILD_TESTS "Build the tests of the SDK" ${PROJECT_IS_TOP_LEVEL})
option(NEUROTRADER_SDK_WARNINGS_AS_ERRORS "Fail the build of the tests on a warning" OFF)

if(PROJECT_IS_TOP_LEVEL)
  set(CMAKE_CXX_EXTENSIONS OFF)
  include(cmake/format.cmake)
endif()

if(NEUROTRADER_SDK_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
