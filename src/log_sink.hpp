// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Where log lines go: the function the engine installed, once it has.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "neurotrader/json.hpp"

namespace neurotrader::detail {

using LogSink = void (*)(std::uint32_t level, const std::uint8_t *target, std::size_t target_len,
                         const std::uint8_t *message, std::size_t message_len);

// False if a sink was installed before. The first one stays.
bool install_log_sink(LogSink sink) noexcept;

void write_log(std::uint32_t level, std::string_view target, std::string_view message) noexcept;

// The target of every line an algorithm writes. The engine filters its log by target, and
// this is the one it keeps for algorithms.
inline constexpr std::string_view algorithm_target = "ALGORITHM";

// While one of these lives, the lines that its thread writes are collected and do not go to
// the sink. The standalone form uses it: there the log travels with the reply of a call.
//
// Each entry is `{"level", "target", "message"}`. Past `limit` lines the rest are counted,
// and one line at the end says how many were dropped.
class LogCapture {
public:
  static constexpr std::size_t limit = 1000;

  LogCapture(std::string target, std::vector<Json> &entries) noexcept;
  ~LogCapture();
  LogCapture(const LogCapture &) = delete;
  LogCapture &operator=(const LogCapture &) = delete;

  void take(std::uint32_t level, std::string_view message) noexcept;

private:
  std::string target_;
  std::vector<Json> &entries_;
  std::size_t taken_ = 0;
  std::size_t dropped_ = 0;
  LogCapture *outer_;
};

} // namespace neurotrader::detail
