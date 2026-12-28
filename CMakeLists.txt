# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# 3.22 is what Ubuntu 22.04 installs, and nothing here may need a newer one.
cmake_minimum_required(VERSION 3.22)

project(
  neurotrader_sdk
  VERSION 0.1.0
  DESCRIPTION "The C++ SDK for Neurotrader algorithms"
  LANGUAGES CXX)

# The version of a pre-release ends in a label, as in 0.1.0-beta.6, and CMake's own version holds
# numbers only. The whole version is therefore put together here. It is what a plugin reports to
# Neurotrader, and the tag of a release has to say the same. A release without a label has an
# empty one.
set(NEUROTRADER_SDK_PRERELEASE "beta.6")
set(NEUROTRADER_SDK_VERSION "${PROJECT_VERSION}")
if(NEUROTRADER_SDK_PRERELEASE)
  string(APPEND NEUROTRADER_SDK_VERSION "-${NEUROTRADER_SDK_PRERELEASE}")
endif()

# The tests, the examples and the formatting targets are for work on the SDK itself. A project
# that fetches the SDK gets the library and the functions that make a plugin and a program,
# and nothing else.
option(NEUROTRADER_SDK_BUILD_TESTS "Build the tests of the SDK" ${PROJECT_IS_TOP_LEVEL})
option(NEUROTRADER_SDK_BUILD_EXAMPLES "Build the examples of the SDK" ${PROJECT_IS_TOP_LEVEL})
option(NEUROTRADER_SDK_INSTALL "Add the install rules of the SDK" ${PROJECT_IS_TOP_LEVEL})
option(NEUROTRADER_SDK_WARNINGS_AS_ERRORS "Fail the build of the SDK on a warning" OFF)

include(cmake/plugin.cmake)

# A static library, because it becomes part of each plugin: a plugin is one file that needs
# nothing beside it.
add_library(
  neurotrader_sdk STATIC
  src/algorithm.cpp
  src/decimal.cpp
  src/exact.cpp
  src/id.cpp
  src/indicators.cpp
  src/log.cpp
  src/parameters.cpp
  src/plugin.cpp
  src/program.cpp
  src/rules.cpp
  src/schedule.cpp
  src/server.cpp
  src/shared.cpp
  src/slots.cpp
  src/step.cpp
  src/trading.cpp
  src/wire.cpp)
add_library(neurotrader::sdk ALIAS neurotrader_sdk)
target_compile_features(neurotrader_sdk PUBLIC cxx_std_20)
target_include_directories(
  neurotrader_sdk PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                         $<INSTALL_INTERFACE:include>)
# The headers of Boost.Decimal name each other as <boost/decimal/...>, so their folder is on the
# search path of whoever uses the SDK. As a system folder it is searched after a project's own
# and its warnings are not the project's.
set(boost_decimal_dir include/neurotrader/third_party/boost-decimal)
target_include_directories(
  neurotrader_sdk SYSTEM PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/${boost_decimal_dir}>
                                $<INSTALL_INTERFACE:${boost_decimal_dir}>)
# Boost.Decimal passes a 256-bit number by value, and g++ notes in every file that the way such
# a value is passed changed in GCC 4.6. Nothing in a plugin can answer that note, so it is off
# for the SDK and for whoever uses it.
target_compile_options(neurotrader_sdk PUBLIC $<$<CXX_COMPILER_ID:GNU>:-Wno-psabi>)
# So that an installed SDK is `neurotrader::sdk` as well.
set_target_properties(neurotrader_sdk PROPERTIES EXPORT_NAME sdk)
target_compile_definitions(neurotrader_sdk
                           PRIVATE NEUROTRADER_SDK_VERSION="${NEUROTRADER_SDK_VERSION}")

# The servers of the standalone form need threads and sockets. A plugin links the same library
# and takes none of it, because nothing in a plugin refers to the servers.
target_include_directories(neurotrader_sdk SYSTEM PRIVATE
                           ${CMAKE_CURRENT_SOURCE_DIR}/src/third_party)
find_package(Threads REQUIRED)
target_link_libraries(neurotrader_sdk PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(neurotrader_sdk PUBLIC ws2_32)
endif()
if(MSVC)
  set_source_files_properties(src/server.cpp PROPERTIES COMPILE_OPTIONS /bigobj)
endif()
neurotrader_plugin_settings(neurotrader_sdk)
neurotrader_sdk_warnings(neurotrader_sdk)

if(PROJECT_IS_TOP_LEVEL)
  set(CMAKE_CXX_EXTENSIONS OFF)
  include(cmake/format.cmake)
endif()

if(NEUROTRADER_SDK_INSTALL)
  include(cmake/install.cmake)
endif()

if(NEUROTRADER_SDK_BUILD_EXAMPLES)
  add_subdirectory(examples/crossover)
endif()

# The release archive carries no tests.
if(NEUROTRADER_SDK_BUILD_TESTS AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt)
  enable_testing()
  add_subdirectory(tests)
endif()
