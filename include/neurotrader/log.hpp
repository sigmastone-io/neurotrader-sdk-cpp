// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Writing to the engine's log.

#pragma once

#include <cstdint>
#include <string_view>

namespace neurotrader {

enum class LogLevel : std::uint32_t { error = 1, warn = 2, info = 3, debug = 4, trace = 5 };

// Writes lines to the engine's log. The engine filters them by its own configuration.
//
// A line written before the engine has connected its log, or in a test, is dropped.
class Logger {
public:
  void write(LogLevel level, std::string_view message) const noexcept;

  void error(std::string_view message) const noexcept { write(LogLevel::error, message); }
  void warn(std::string_view message) const noexcept { write(LogLevel::warn, message); }
  void info(std::string_view message) const noexcept { write(LogLevel::info, message); }
  void debug(std::string_view message) const noexcept { write(LogLevel::debug, message); }
  void trace(std::string_view message) const noexcept { write(LogLevel::trace, message); }
};

} // namespace neurotrader
