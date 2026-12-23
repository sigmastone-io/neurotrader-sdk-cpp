# SPDX-FileCopyrightText: 2026 Sigmastone OÜ
# SPDX-License-Identifier: MPL-2.0

# The install rules, for whoever packages the SDK. A project of an author's does not need
# them: it fetches the sources, and the SDK is compiled with the project.
#
# What is installed is the library as this build compiled it. A project that finds it has to
# use the same compiler, and on Windows the same configuration, Release or Debug.

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(package_dir ${CMAKE_INSTALL_LIBDIR}/cmake/neurotrader_sdk)

install(TARGETS neurotrader_sdk EXPORT neurotrader_sdk-targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN "*.hpp")
install(EXPORT neurotrader_sdk-targets NAMESPACE neurotrader:: DESTINATION ${package_dir})

configure_package_config_file(
  cmake/config.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/neurotrader_sdk-config.cmake
  INSTALL_DESTINATION ${package_dir})
# Before 1.0 a minor version may change what an algorithm is written against.
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/neurotrader_sdk-config-version.cmake
  COMPATIBILITY SameMinorVersion)
install(
  FILES ${CMAKE_CURRENT_BINARY_DIR}/neurotrader_sdk-config.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/neurotrader_sdk-config-version.cmake
        cmake/plugin.cmake
        cmake/plugin.map
        cmake/plugin.exports
  DESTINATION ${package_dir})

# The licences of the SDK and of what is compiled into it.
set(licence_dir ${CMAKE_INSTALL_DATADIR}/licenses/neurotrader_sdk)
install(FILES LICENSE DESTINATION ${licence_dir})
install(
  FILES include/neurotrader/third_party/nlohmann/LICENSE.MIT
  DESTINATION ${licence_dir}
  RENAME nlohmann-json.LICENSE.MIT)
install(
  FILES include/neurotrader/third_party/boost-decimal/LICENSE_1_0.txt
  DESTINATION ${licence_dir}
  RENAME boost-decimal.LICENSE_1_0.txt)
install(
  FILES src/third_party/httplib/LICENSE
  DESTINATION ${licence_dir}
  RENAME cpp-httplib.LICENSE)
