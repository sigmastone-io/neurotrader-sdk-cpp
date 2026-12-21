// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Declarations of the indicators an algorithm wants.
//
// Nothing here computes a value. The engine computes every declared indicator, for every
// language, so a moving average is the same number whether the algorithm is written in C++ or
// is one of the engine's own. The engine also warms the indicators of a live run and keeps
// them across a pause.
//
// The functions below cover the kinds the engine knows today. `indicator` takes any kind by
// its name, so a kind that a later engine adds can be used without a new version of the SDK.

#pragma once

#include <optional>
#include <span>
#include <string>

#include "neurotrader/json.hpp"

namespace neurotrader {

// Which ticker feeds an indicator.
class Source {
public:
  // The algorithm's first ticker.
  static Source first() { return Source("first", {}, {}); }
  // Each of the algorithm's tickers, with an indicator of its own.
  static Source all() { return Source("all", {}, {}); }
  // One ticker, named by its symbol and its market, because a symbol alone does not identify
  // one.
  static Source of(std::string symbol, std::string market) {
    return Source({}, std::move(symbol), std::move(market));
  }

  Json to_json() const;

private:
  Source(std::string rule, std::string symbol, std::string market)
      : rule_(std::move(rule)), symbol_(std::move(symbol)), market_(std::move(market)) {}

  std::string rule_;
  std::string symbol_;
  std::string market_;
};

// What goes with an indicator beyond its own parameters.
struct IndicatorOptions {
  Source source = Source::first();
  // What a chart calls the indicator, where that is not its name.
  std::optional<std::string> label = std::nullopt;
};

// One declared indicator. The functions below make these.
struct Indicator {
  std::string name;
  std::string kind;
  Json params = Json::object();
  IndicatorOptions options;

  Json to_json() const;
};

// An indicator of any kind the engine knows, with its parameters as a JSON object. The engine
// refuses an unknown kind by name before a run starts. Throws `std::invalid_argument` for a
// name that is empty or holds '.' or '@', which separate the parts of a series name.
Indicator indicator(std::string name, std::string kind, Json params = Json::object(),
                    IndicatorOptions options = {});

// The simple moving average of the close over `period` candles.
Indicator sma(std::string name, int period, IndicatorOptions options = {});
// The exponential moving average, with a smoothing factor of 2 / (period + 1).
Indicator ema(std::string name, int period, IndicatorOptions options = {});
// The exponential moving average with a smoothing factor of its own, above 0 and at most 1.
Indicator ema(std::string name, int period, double multiplier, IndicatorOptions options = {});
// Bollinger bands, `multiplier` standard deviations wide. The series are `upper`, `middle`
// and `lower`.
Indicator bollinger(std::string name, int period = 20, double multiplier = 2.0,
                    IndicatorOptions options = {});
// The relative strength index, from 0 to 100.
Indicator rsi(std::string name, int period = 14, IndicatorOptions options = {});
// The rate of change of the close over `period` candles, in percent.
Indicator roc(std::string name, int period = 10, IndicatorOptions options = {});
// The moving average convergence divergence. The series are `macd`, `signal` and `histogram`.
Indicator macd(std::string name, int fast_period = 12, int slow_period = 26, int signal_period = 9,
               IndicatorOptions options = {});
// The highest high and the lowest low of `period` candles. The series are `upper` and
// `lower`.
Indicator donchian(std::string name, int period = 20, IndicatorOptions options = {});
// The average true range, in the price's own unit.
Indicator atr(std::string name, int period = 14, IndicatorOptions options = {});

// The document the engine reads, or nothing where nothing is declared. Throws
// `std::invalid_argument` if two indicators have the same name.
std::optional<Json> declaration(std::span<const Indicator> indicators);

} // namespace neurotrader
