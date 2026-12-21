# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# Two optional targets, `format` and `format-check`. Neither is part of a build, and a machine
# without clang-format builds the SDK as any other does.
#
# The output of clang-format changes between major versions, so the version is fixed. Another
# one still formats, with a warning, and may disagree with the check that CI runs.

set(NEUROTRADER_SDK_CLANG_FORMAT_MAJOR 22)

find_program(NEUROTRADER_SDK_CLANG_FORMAT
             NAMES clang-format-${NEUROTRADER_SDK_CLANG_FORMAT_MAJOR} clang-format)
if(NOT NEUROTRADER_SDK_CLANG_FORMAT)
  return()
endif()

execute_process(
  COMMAND ${NEUROTRADER_SDK_CLANG_FORMAT} --version
  OUTPUT_VARIABLE clang_format_version
  OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT clang_format_version MATCHES "version ${NEUROTRADER_SDK_CLANG_FORMAT_MAJOR}\\.")
  message(WARNING "The SDK is formatted with clang-format "
                  "${NEUROTRADER_SDK_CLANG_FORMAT_MAJOR}, and this is: ${clang_format_version}")
endif()

file(GLOB_RECURSE format_sources CONFIGURE_DEPENDS
     ${PROJECT_SOURCE_DIR}/include/*.hpp ${PROJECT_SOURCE_DIR}/src/*.hpp
     ${PROJECT_SOURCE_DIR}/src/*.cpp ${PROJECT_SOURCE_DIR}/tests/*.hpp
     ${PROJECT_SOURCE_DIR}/tests/*.cpp ${PROJECT_SOURCE_DIR}/examples/*.hpp
     ${PROJECT_SOURCE_DIR}/examples/*.cpp)

add_custom_target(
  format
  COMMAND ${NEUROTRADER_SDK_CLANG_FORMAT} -i ${format_sources}
  COMMENT "Formatting the sources"
  VERBATIM)

add_custom_target(
  format-check
  COMMAND ${NEUROTRADER_SDK_CLANG_FORMAT} --dry-run --Werror ${format_sources}
  COMMENT "Checking the format of the sources"
  VERBATIM)
