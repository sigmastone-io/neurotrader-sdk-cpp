// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/indicators.hpp"

#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace neurotrader {

namespace {

constexpr int declaration_version = 1;

// A number of candles.
int window(const char *name, int value) {
  if (value < 1) {
    throw std::invalid_argument(std::string(name) + " must be at least 1, not " +
                                std::to_string(value));
  }
  return value;
}

} // namespace

Json Source::to_json() const {
  if (rule_.empty()) {
    return {{"symbol", symbol_}, {"market", market_}};
  }
  return rule_;
}

Json Indicator::to_json() const {
  Json wire = {{"name", name}, {"kind", kind}, {"params", params}};
  wire["source"] = options.source.to_json();
  if (options.label) {
    wire["label"] = *options.label;
  }
  return wire;
}

Indicator indicator(std::string name, std::string kind, Json params, IndicatorOptions options) {
  if (name.find_first_not_of(" \t\r\n") == std::string::npos) {
    throw std::invalid_argument("an indicator needs a name");
  }
  for (const char separator : {'.', '@'}) {
    if (name.find(separator) != std::string::npos) {
      throw std::invalid_argument(std::string("'") + separator +
                                  "' separates the parts of a series name and cannot be in an "
                                  "indicator's name: \"" +
                                  name + "\"");
    }
  }
  if (!params.is_object()) {
    throw std::invalid_argument("the parameters of the indicator \"" + name +
                                "\" must be a JSON object");
  }
  return {std::move(name), std::move(kind), std::move(params), std::move(options)};
}

Indicator sma(std::string name, int period, IndicatorOptions options) {
  return indicator(std::move(name), "sma", {{"period", window("period", period)}},
                   std::move(options));
}

Indicator ema(std::string name, int period, IndicatorOptions options) {
  return indicator(std::move(name), "ema", {{"period", window("period", period)}},
                   std::move(options));
}

Indicator ema(std::string name, int period, double multiplier, IndicatorOptions options) {
  if (!(multiplier > 0.0 && multiplier <= 1.0)) {
    throw std::invalid_argument("multiplier is a smoothing factor above 0 and at most 1, not " +
                                std::to_string(multiplier));
  }
  return indicator(std::move(name), "ema",
                   {{"period", window("period", period)}, {"multiplier", multiplier}},
                   std::move(options));
}

Indicator bollinger(std::string name, int period, double multiplier, IndicatorOptions options) {
  if (!(multiplier > 0.0 && std::isfinite(multiplier))) {
    throw std::invalid_argument("multiplier is a positive number of standard deviations, not " +
                                std::to_string(multiplier));
  }
  return indicator(std::move(name), "bollinger",
                   {{"period", window("period", period)}, {"multiplier", multiplier}},
                   std::move(options));
}

Indicator rsi(std::string name, int period, IndicatorOptions options) {
  return indicator(std::move(name), "rsi", {{"period", window("period", period)}},
                   std::move(options));
}

Indicator roc(std::string name, int period, IndicatorOptions options) {
  return indicator(std::move(name), "roc", {{"period", window("period", period)}},
                   std::move(options));
}

Indicator macd(std::string name, int fast_period, int slow_period, int signal_period,
               IndicatorOptions options) {
  Json params = {{"fast_period", window("fast_period", fast_period)},
                 {"slow_period", window("slow_period", slow_period)},
                 {"signal_period", window("signal_period", signal_period)}};
  if (fast_period >= slow_period) {
    throw std::invalid_argument("fast_period (" + std::to_string(fast_period) +
                                ") must be shorter than slow_period (" +
                                std::to_string(slow_period) + ")");
  }
  return indicator(std::move(name), "macd", std::move(params), std::move(options));
}

Indicator donchian(std::string name, int period, IndicatorOptions options) {
  return indicator(std::move(name), "donchian", {{"period", window("period", period)}},
                   std::move(options));
}

Indicator atr(std::string name, int period, IndicatorOptions options) {
  return indicator(std::move(name), "atr", {{"period", window("period", period)}},
                   std::move(options));
}

std::optional<Json> declaration(std::span<const Indicator> indicators) {
  if (indicators.empty()) {
    return std::nullopt;
  }
  std::set<std::string_view> names;
  Json entries = Json::array();
  for (const auto &entry : indicators) {
    if (!names.insert(entry.name).second) {
      throw std::invalid_argument("two indicators are called \"" + entry.name + "\"");
    }
    entries.push_back(entry.to_json());
  }
  return Json{{"version", declaration_version}, {"indicators", std::move(entries)}};
}

} // namespace neurotrader
