// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Orders, what becomes of them, and the account they are placed from.

#pragma once

#include <optional>
#include <utility>
#include <vector>

#include "neurotrader/abi/record.hpp"
#include "neurotrader/id.hpp"
#include "neurotrader/market.hpp"

namespace neurotrader {

enum class Side { buy, sell };

enum class OrderStatus {
  pending,
  open,
  triggered,
  partially_filled,
  filled,
  canceled,
  rejected,
  expired,
};

enum class OrderKind { market, limit, stop_market, stop_limit, take_profit, stop_loss };

// The type of an order, with the prices it needs. The functions below make one, and each
// throws `std::invalid_argument` for a price that is not a finite number above zero.
struct OrderType {
  OrderKind kind = OrderKind::market;
  // The stop or trigger price, for the kinds that have one.
  std::optional<double> trigger_price;
  // The limit price, for the kinds that have one.
  std::optional<double> limit_price;
};

// Trades at once, at whatever price there is.
OrderType market() noexcept;
// Trades at `price` or better.
OrderType limit(double price);
// Becomes a market order once the price reaches `stop_price`.
OrderType stop_market(double stop_price);
// Becomes a limit order at `limit_price` once the price reaches `stop_price`.
OrderType stop_limit(double stop_price, double limit_price);
// Closes a position at a gain once the price reaches `trigger_price`.
OrderType take_profit(double trigger_price);
// Closes a position at a loss once the price reaches `trigger_price`.
OrderType stop_loss(double trigger_price);

enum class TimeInForceKind {
  good_till_canceled,
  immediate_or_cancel,
  fill_or_kill,
  good_till_date,
  day,
};

// How long an order stays in force. `until` is read for `good_till_date` alone.
struct TimeInForce {
  TimeInForceKind kind = TimeInForceKind::good_till_canceled;
  Time until{};
};

inline TimeInForce good_till_canceled() noexcept { return {}; }
inline TimeInForce immediate_or_cancel() noexcept {
  return {TimeInForceKind::immediate_or_cancel, {}};
}
inline TimeInForce fill_or_kill() noexcept { return {TimeInForceKind::fill_or_kill, {}}; }
// The order expires at the close of the session it was placed in.
inline TimeInForce day() noexcept { return {TimeInForceKind::day, {}}; }
// The order is withdrawn at `until`.
inline TimeInForce good_till_date(Time until) noexcept {
  return {TimeInForceKind::good_till_date, until};
}

// An order the algorithm has outstanding, as the broker reports it.
//
// `filled_quantity`, `filled_notional` and `fees` are the sums of its executions so far.
struct Order {
  Id id;
  // Set when the broker made the order itself, as it does when a stop fires. It then names
  // the order that the algorithm placed.
  std::optional<Id> parent_id;
  std::optional<Id> oco_group;
  Id ticker;
  Side side = Side::buy;
  OrderType order_type;
  double quantity = 0.0;
  OrderStatus status = OrderStatus::pending;
  TimeInForce time_in_force;
  Time created_at;
  Time updated_at;
  double filled_quantity = 0.0;
  double filled_notional = 0.0;
  double fees = 0.0;
  double leverage = 1.0;

  // What is left to trade.
  double remaining_quantity() const noexcept {
    return quantity > filled_quantity ? quantity - filled_quantity : 0.0;
  }

  // The average price of everything that traded, or nothing if nothing did.
  std::optional<double> average_fill_price() const noexcept {
    if (filled_quantity > 0.0) {
      return filled_notional / filled_quantity;
    }
    return std::nullopt;
  }
};

// One execution of one of the algorithm's orders.
struct Fill {
  Id order_id;
  // Set when the broker made the order itself. It then names the order that the algorithm
  // placed.
  std::optional<Id> parent_id;
  Id ticker;
  Side side = Side::buy;
  double price = 0.0;
  double quantity = 0.0;
  double fee = 0.0;
  Id fee_asset;
  Time time;
};

// How much of one asset the account has.
//
// The broker holds `frozen` against orders that rest in the book. Only `free` can be spent.
struct Holding {
  double free = 0.0;
  double frozen = 0.0;

  double total() const noexcept { return free + frozen; }
};

// What is owed in one asset.
struct Liability {
  double borrowed = 0.0;
  double interest = 0.0;

  double total() const noexcept { return borrowed + interest; }
};

// What a margin account offers, and the margin levels at which the broker acts.
struct MarginTerms {
  // The leverage levels on offer, ascending. An order may also ask for 1.0, which is spot.
  std::vector<double> leverage_levels;
  double margin_call_level = 0.0;
  double normal_level = 0.0;
  double liquidation_level = 0.0;
};

// Cash split by settlement, on an account whose trades do not settle at once.
struct Settlement {
  // Cash that may be spent.
  double settled = 0.0;
  // Proceeds that have not settled yet.
  double unsettled = 0.0;
};

// The account beyond its balances, valued in the primary quote asset of the run.
struct Account {
  double assets = 0.0;
  double liabilities = 0.0;
  double equity = 0.0;
  // Assets over liabilities. Empty while nothing is owed.
  std::optional<double> margin_level;
  bool margin_call = false;
  bool liquidated = false;
  // What is owed in each asset, in ascending order of the asset's id.
  std::vector<std::pair<Id, Liability>> borrowings;
  // Empty on a spot account.
  std::optional<MarginTerms> terms;
  // Empty on an account whose trades settle at once.
  std::optional<Settlement> settlement;

  // What is owed in one asset. An asset in which nothing is owed is a zero.
  Liability borrowing(const Id &asset) const noexcept;
};

// What goes with an order beyond its type.
struct OrderOptions {
  TimeInForce time_in_force = {};
  // One of the account's leverage levels, or 1.0 for an order paid from the balance alone.
  double leverage = 1.0;
};

// One thing the algorithm wants done: an order to place, to cancel or to close. `buy`,
// `sell`, `cancel` and `close` make one.
//
// An order cannot be changed, so moving one is a cancellation followed by a new order, in
// that order: the broker works through the list from the front, and the cancellation releases
// what the new order needs.
class Action {
public:
  // The record that crosses to the engine.
  const abi::Action &record() const noexcept { return record_; }

  bool is_submission() const noexcept { return record_.kind == abi::tag::action_submit; }
  // The ticker of a submission. The all-zero id for a cancellation or a close.
  Id ticker() const noexcept { return Id(record_.ticker); }

private:
  friend Action submit(const Id &, Side, double, const OrderType &, const OrderOptions &);
  friend Action cancel(const Id &) noexcept;
  friend Action close(const Id &) noexcept;

  explicit Action(const abi::Action &record) noexcept : record_(record) {}

  abi::Action record_;
};

// An order on the ticker with this id. Throws `std::invalid_argument` for a quantity that is
// not a finite number above zero, and for a leverage below 1.
//
// The engine gives the order its id, so the algorithm learns it from the open orders of the
// next step, or from a fill.
Action submit(const Id &ticker, Side side, double quantity, const OrderType &order_type = {},
              const OrderOptions &options = {});

// An order to buy `quantity` units of the ticker's base asset, at market unless `order_type`
// says otherwise.
inline Action buy(const Ticker &ticker, double quantity, const OrderType &order_type = {},
                  const OrderOptions &options = {}) {
  return submit(ticker.id, Side::buy, quantity, order_type, options);
}

// The same as `buy`, for an order that sells.
inline Action sell(const Ticker &ticker, double quantity, const OrderType &order_type = {},
                   const OrderOptions &options = {}) {
  return submit(ticker.id, Side::sell, quantity, order_type, options);
}

// Withdraws an order that has not traded in full, and releases what it froze.
Action cancel(const Id &order_id) noexcept;
inline Action cancel(const Order &order) noexcept { return cancel(order.id); }

// Closes an open order and takes the gain or the loss.
Action close(const Id &order_id) noexcept;
inline Action close(const Order &order) noexcept { return close(order.id); }

} // namespace neurotrader
