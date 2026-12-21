// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/log.hpp"

#include <atomic>
#include <string>

#include "log_sink.hpp"

namespace neurotrader {

namespace detail {

namespace {

std::atomic<LogSink> &installed() noexcept {
  static std::atomic<LogSink> sink{nullptr};
  return sink;
}

thread_local LogCapture *capture = nullptr;

const char *level_word(std::uint32_t level) noexcept {
  switch (level) {
  case 1:
    return "error";
  case 2:
    return "warn";
  case 3:
    return "info";
  case 4:
    return "debug";
  default:
    return "trace";
  }
}

Json entry(const char *level, const std::string &target, std::string message) {
  Json line = Json::object();
  line["level"] = level;
  line["target"] = target;
  line["message"] = std::move(message);
  return line;
}

} // namespace

LogCapture::LogCapture(std::string target, std::vector<Json> &entries) noexcept
    : target_(std::move(target)), entries_(entries), outer_(capture) {
  capture = this;
}

LogCapture::~LogCapture() {
  capture = outer_;
  if (dropped_ == 0) {
    return;
  }
  try {
    entries_.push_back(
        entry("warn", "neurotrader",
              std::to_string(dropped_) + " more lines were logged in one call and dropped"));
  } catch (...) {
  }
}

void LogCapture::take(std::uint32_t level, std::string_view message) noexcept {
  if (taken_ >= limit) {
    ++dropped_;
    return;
  }
  try {
    entries_.push_back(entry(level_word(level), target_, std::string(message)));
    ++taken_;
  } catch (...) {
  }
}

bool install_log_sink(LogSink sink) noexcept {
  LogSink none = nullptr;
  return installed().compare_exchange_strong(none, sink);
}

void write_log(std::uint32_t level, std::string_view target, std::string_view message) noexcept {
  if (capture != nullptr) {
    capture->take(level, message);
    return;
  }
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
