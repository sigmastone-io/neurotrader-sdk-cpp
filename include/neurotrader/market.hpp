// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// What the algorithm is told about the market: its tickers and their candles.

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "neurotrader/decimal.hpp"
#include "neurotrader/id.hpp"

namespace neurotrader {

// A moment, in microseconds since the Unix epoch, in UTC.
using Time = std::chrono::sys_time<std::chrono::microseconds>;

enum class AssetClass { fiat, crypto, stock, etf, fund };

// One instrument that the algorithm reads, and may trade.
//
// `base` and `quote` are the ids of the two assets, which holdings are keyed by. Buying one
// unit of a ticker pays its price in `quote` and receives one unit of `base`. The classes are
// empty where Neurotrader does not say them.
struct Ticker {
  Id id;
  std::string symbol;
  Id base;
  Id quote;
  std::string market;
  std::optional<AssetClass> base_class;
  std::optional<AssetClass> quote_class;
};

// One closed candle. The engine never hands over a candle that is still forming.
//
// Each price is here twice. `close` is exact, for a decision: a comparison with the price of an
// order, or the size of one. `close_f64` is the nearest double, for a comparison with an
// indicator and for any other calculation.
struct Candle {
  Time open_time;
  Time close_time;
  Decimal open{};
  Decimal high{};
  Decimal low{};
  Decimal close{};
  double open_f64 = 0.0;
  double high_f64 = 0.0;
  double low_f64 = 0.0;
  double close_f64 = 0.0;
  double volume = 0.0;
  double quote_asset_volume = 0.0;
  std::uint64_t number_of_trades = 0;
  double taker_buy_base_asset_volume = 0.0;
  double taker_buy_quote_asset_volume = 0.0;
};

} // namespace neurotrader
