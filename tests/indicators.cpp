// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// The declaration the engine reads.

#include <stdexcept>
#include <vector>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;

TEST_CASE("nothing declared is no document") { CHECK_FALSE(nt::declaration({}).has_value()); }

TEST_CASE("the declaration is the document the engine reads") {
  const std::vector<nt::Indicator> declared = {
      nt::sma("fast", 9),
      nt::bollinger("bb", 20, 2.5, {.source = nt::Source::all(), .label = "Bands"}),
      nt::ema("smooth", 5, 0.25, {.source = nt::Source::of("ETHEUR", "binance")}),
      nt::indicator("later", "a_kind_of_tomorrow", {{"depth", 3}}),
  };
  const auto document = nt::declaration(declared);
  REQUIRE(document.has_value());
  const auto expected = nt::Json::parse(R"({
    "version": 1,
    "indicators": [
      {"name": "fast", "kind": "sma", "params": {"period": 9}, "source": "first"},
      {"name": "bb", "kind": "bollinger", "params": {"period": 20, "multiplier": 2.5},
       "source": "all", "label": "Bands"},
      {"name": "smooth", "kind": "ema", "params": {"period": 5, "multiplier": 0.25},
       "source": {"symbol": "ETHEUR", "market": "binance"}},
      {"name": "later", "kind": "a_kind_of_tomorrow", "params": {"depth": 3}, "source": "first"}
    ]
  })");
  CHECK(*document == expected);
}

TEST_CASE("every kind has its parameters") {
  CHECK(nt::rsi("r").params == nt::Json{{"period", 14}});
  CHECK(nt::roc("r").params == nt::Json{{"period", 10}});
  CHECK(nt::atr("r").params == nt::Json{{"period", 14}});
  CHECK(nt::donchian("r").params == nt::Json{{"period", 20}});
  CHECK(nt::ema("r", 12).params == nt::Json{{"period", 12}});
  CHECK(nt::macd("r").params ==
        nt::Json{{"fast_period", 12}, {"slow_period", 26}, {"signal_period", 9}});
}

TEST_CASE("a declaration that cannot be meant is refused where it is written") {
  CHECK_THROWS_AS(nt::sma("", 9), std::invalid_argument);
  CHECK_THROWS_AS(nt::sma("a.b", 9), std::invalid_argument);
  CHECK_THROWS_AS(nt::sma("a@b", 9), std::invalid_argument);
  CHECK_THROWS_AS(nt::sma("fast", 0), std::invalid_argument);
  CHECK_THROWS_AS(nt::ema("fast", 9, 1.5), std::invalid_argument);
  CHECK_THROWS_AS(nt::bollinger("bb", 20, 0.0), std::invalid_argument);
  CHECK_THROWS_AS(nt::macd("m", 26, 12), std::invalid_argument);
  const std::vector<nt::Indicator> twice = {nt::sma("fast", 9), nt::ema("fast", 5)};
  CHECK_THROWS_AS(nt::declaration(twice), std::invalid_argument);
}
