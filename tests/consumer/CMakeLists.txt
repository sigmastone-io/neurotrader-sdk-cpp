# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# A project of an author's, as small as one can be, to check that the SDK can be used from
# outside. It is not part of the SDK's build: CI configures it on its own, once for each way
# to get the SDK.
#
#   -DNEUROTRADER_SDK_ARCHIVE=<file>   fetch the release archive, as the README describes
#   (neither)                          find an installed SDK, with CMAKE_PREFIX_PATH

cmake_minimum_required(VERSION 3.22)
project(consumer LANGUAGES CXX)

# From CMake 3.24 on: give the files of a fetched archive the time they were unpacked at.
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

if(NEUROTRADER_SDK_ARCHIVE)
  include(FetchContent)
  file(SHA256 ${NEUROTRADER_SDK_ARCHIVE} archive_hash)
  FetchContent_Declare(
    neurotrader_sdk
    URL ${NEUROTRADER_SDK_ARCHIVE}
    URL_HASH SHA256=${archive_hash})
  FetchContent_MakeAvailable(neurotrader_sdk)
else()
  find_package(neurotrader_sdk 0.1 CONFIG REQUIRED)
endif()

neurotrader_add_plugin(hold plugin.cpp)
neurotrader_add_program(hold_program main.cpp)
