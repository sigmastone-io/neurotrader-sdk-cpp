// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// A step of the remote protocol: from the engine's JSON to the records that `Step` reads, and
// from an action to the JSON the engine reads.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "neurotrader/abi/frame.hpp"
#include "neurotrader/json.hpp"
#include "neurotrader/step.hpp"
#include "neurotrader/trading.hpp"

namespace neurotrader::detail {

// A time as RFC 3339 writes it, in microseconds since the Unix epoch. Throws
// `std::invalid_argument` for text that is not one, or that names no time zone.
std::int64_t time_from_text(const std::string &text);

// The same in the other direction, in UTC, with a fraction only where there is one.
std::string time_to_text(std::int64_t microseconds);

// One step as the engine's JSON gives it. The views of `request()` are into this object.
struct StepData {
  // Throws `Json::exception` or `std::invalid_argument` for what cannot be read.
  explicit StepData(const Json &params);

  abi::StepRequest request() const noexcept;

  std::vector<abi::Candle> candles;
  std::vector<abi::Holding> holdings;
  std::vector<abi::OrderView> orders;
  std::optional<abi::Account> account;
  std::vector<abi::Liability> liabilities;
  std::vector<double> indicators;
  SeriesIndex series;
  std::vector<Fill> fills;
};

Json action_to_json(const abi::Action &record);

} // namespace neurotrader::detail
