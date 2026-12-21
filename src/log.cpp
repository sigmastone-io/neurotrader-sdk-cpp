// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/log.hpp"

#include <atomic>

#include "log_sink.hpp"

namespace neurotrader {

namespace detail {

namespace {

std::atomic<LogSink> &installed() noexcept {
  static std::atomic<LogSink> sink{nullptr};
  return sink;
}

} // namespace

bool install_log_sink(LogSink sink) noexcept {
  LogSink none = nullptr;
  return installed().compare_exchange_strong(none, sink);
}

void write_log(std::uint32_t level, std::string_view target, std::string_view message) noexcept {
  const LogSink sink = installed().load(std::memory_order_acquire);
  if (sink == nullptr) {
    return;
  }
  sink(level, reinterpret_cast<const std::uint8_t *>(target.data()), target.size(),
       reinterpret_cast<const std::uint8_t *>(message.data()), message.size());
}

} // namespace detail

void Logger::write(LogLevel level, std::string_view message) const noexcept {
  detail::write_log(static_cast<std::uint32_t>(level), detail::algorithm_target, message);
}

} // namespace neurotrader
