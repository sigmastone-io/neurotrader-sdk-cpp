// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// One step of a run: everything the algorithm may look at to decide.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "neurotrader/abi/frame.hpp"
#include "neurotrader/market.hpp"
#include "neurotrader/trading.hpp"

namespace neurotrader {

// The names of the series that the engine computes for one instance, each with its position
// among the values of a step.
class SeriesIndex {
public:
  SeriesIndex() = default;
  // `columns` are the full names, such as "fast" or "bb.upper@BTCEUR", in the engine's order.
  explicit SeriesIndex(std::vector<std::string> columns);

  std::size_t size() const noexcept { return columns_.size(); }
  const std::vector<std::string> &columns() const noexcept { return columns_; }
  // The position of a series, or nothing for a name that is not declared.
  std::optional<std::size_t> position(std::string_view column) const noexcept;

private:
  std::vector<std::string> columns_;
  std::vector<std::pair<std::string, std::size_t>> sorted_;
};

// One time boundary of the run.
//
// A step is a boundary and not a candle. With several tickers, one of them may have no candle
// here, and then `candle` answers nothing for it.
//
// A step is valid during the call to `Algorithm::step` that received it, and no longer: it
// reads the engine's buffer where it lies. Copy out what the algorithm has to keep.
class Step {
public:
  // What a step is made from. The engine's side of the SDK fills this in; a test may too.
  struct Parts {
    std::uint64_t number = 0;
    abi::StepRequest request;
    const SeriesIndex *series = nullptr;
    std::span<const Fill> fills;
  };

  explicit Step(const Parts &parts) noexcept : parts_(parts) {}

  // The count of the steps of this run, from 1. It starts again after a pause.
  std::uint64_t number() const noexcept { return parts_.number; }

  // The candle of one ticker, or nothing if none closed at this boundary.
  std::optional<Candle> candle(const Id &ticker) const noexcept;
  std::optional<Candle> candle(const Ticker &ticker) const noexcept { return candle(ticker.id); }

  // What the account holds of one asset, such as `ticker.quote`. An asset it does not hold is
  // a zero.
  Holding holding(const Id &asset) const noexcept;

  // The algorithm's orders that still work at the broker, in the broker's order.
  //
  // They are supplied because an algorithm knows what it asked for and not what became of it.
  const std::vector<Order> &open_orders() const;

  // What the broker executed for the algorithm since its previous step.
  std::span<const Fill> fills() const noexcept { return parts_.fills; }

  // Equity, liabilities and the margin terms.
  const Account &account() const;

  // The value of one declared series. It includes the candle of this step.
  //
  // Empty means that the indicator is still warming up. It is not NaN, because a comparison
  // with NaN is silently false.
  //
  // An indicator with several outputs names each of them, as in "bb.upper". One declared with
  // `Source::all()` has a series for each ticker, and `ticker` says which.
  //
  // Throws `std::out_of_range` for a series that `indicators()` does not declare, with a
  // message that lists the series there are.
  std::optional<double> indicator(std::string_view name) const;
  std::optional<double> indicator(std::string_view name, const Ticker &ticker) const;

private:
  Parts parts_;
  mutable std::optional<std::vector<Order>> orders_;
  mutable std::optional<Account> account_;
};

} // namespace neurotrader
