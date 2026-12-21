// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/trading.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace neurotrader {

namespace {

// A finite number above zero, or an error on the author's own line. The engine refuses the
// same values, but there the message arrives in a log, one step later.
double positive(const char *name, double value) {
  if (!std::isfinite(value) || value <= 0.0) {
    throw std::invalid_argument(std::string(name) + " must be a finite number above zero, not " +
                                std::to_string(value));
  }
  return value;
}

double price_or_nan(const std::optional<double> &price) noexcept {
  return price.value_or(std::numeric_limits<double>::quiet_NaN());
}

std::uint8_t tag_of(OrderKind kind) noexcept {
  switch (kind) {
  case OrderKind::market:
    return abi::tag::type_market;
  case OrderKind::limit:
    return abi::tag::type_limit;
  case OrderKind::stop_market:
    return abi::tag::type_stop_market;
  case OrderKind::stop_limit:
    return abi::tag::type_stop_limit;
  case OrderKind::take_profit:
    return abi::tag::type_take_profit;
  case OrderKind::stop_loss:
    return abi::tag::type_stop_loss;
  }
  return abi::tag::type_market;
}

std::uint8_t tag_of(TimeInForceKind kind) noexcept {
  switch (kind) {
  case TimeInForceKind::good_till_canceled:
    return abi::tag::tif_gtc;
  case TimeInForceKind::immediate_or_cancel:
    return abi::tag::tif_ioc;
  case TimeInForceKind::fill_or_kill:
    return abi::tag::tif_fok;
  case TimeInForceKind::good_till_date:
    return abi::tag::tif_gtd;
  case TimeInForceKind::day:
    return abi::tag::tif_day;
  }
  return abi::tag::tif_gtc;
}

bool has_trigger(OrderKind kind) noexcept {
  return kind != OrderKind::market && kind != OrderKind::limit;
}

bool has_limit(OrderKind kind) noexcept {
  return kind == OrderKind::limit || kind == OrderKind::stop_limit;
}

abi::Action addressed(std::uint8_t kind, const Id &order_id) noexcept {
  abi::Action record{};
  record.order_id = order_id.bytes();
  record.kind = kind;
  record.trigger_price = std::numeric_limits<double>::quiet_NaN();
  record.limit_price = std::numeric_limits<double>::quiet_NaN();
  return record;
}

} // namespace

OrderType market() noexcept { return {}; }

OrderType limit(double price) { return {OrderKind::limit, std::nullopt, positive("price", price)}; }

OrderType stop_market(double stop_price) {
  return {OrderKind::stop_market, positive("stop_price", stop_price), std::nullopt};
}

OrderType stop_limit(double stop_price, double limit_price) {
  return {OrderKind::stop_limit, positive("stop_price", stop_price),
          positive("limit_price", limit_price)};
}

OrderType take_profit(double trigger_price) {
  return {OrderKind::take_profit, positive("trigger_price", trigger_price), std::nullopt};
}

OrderType stop_loss(double trigger_price) {
  return {OrderKind::stop_loss, positive("trigger_price", trigger_price), std::nullopt};
}

Liability Account::borrowing(const Id &asset) const noexcept {
  const auto found = std::lower_bound(
      borrowings.begin(), borrowings.end(), asset,
      [](const std::pair<Id, Liability> &entry, const Id &wanted) { return entry.first < wanted; });
  if (found != borrowings.end() && found->first == asset) {
    return found->second;
  }
  return {};
}

Action submit(const Id &ticker, Side side, double quantity, const OrderType &order_type,
              const OrderOptions &options) {
  abi::Action record{};
  record.kind = abi::tag::action_submit;
  record.ticker = ticker.bytes();
  record.side = side == Side::buy ? abi::tag::side_buy : abi::tag::side_sell;
  record.quantity = positive("quantity", quantity);
  record.order_type = tag_of(order_type.kind);
  if (has_trigger(order_type.kind)) {
    if (!order_type.trigger_price) {
      throw std::invalid_argument("this type of order needs a trigger price");
    }
    positive("trigger_price", *order_type.trigger_price);
  }
  if (has_limit(order_type.kind)) {
    if (!order_type.limit_price) {
      throw std::invalid_argument("this type of order needs a limit price");
    }
    positive("limit_price", *order_type.limit_price);
  }
  record.trigger_price =
      price_or_nan(has_trigger(order_type.kind) ? order_type.trigger_price : std::nullopt);
  record.limit_price =
      price_or_nan(has_limit(order_type.kind) ? order_type.limit_price : std::nullopt);
  record.time_in_force = tag_of(options.time_in_force.kind);
  if (options.time_in_force.kind == TimeInForceKind::good_till_date) {
    record.tif_expiry_us = options.time_in_force.until.time_since_epoch().count();
  }
  if (positive("leverage", options.leverage) < 1.0) {
    throw std::invalid_argument("leverage must be at least 1, not " +
                                std::to_string(options.leverage));
  }
  record.leverage = options.leverage;
  return Action(record);
}

Action cancel(const Id &order_id) noexcept {
  return Action(addressed(abi::tag::action_cancel, order_id));
}

Action close(const Id &order_id) noexcept {
  return Action(addressed(abi::tag::action_close, order_id));
}

} // namespace neurotrader
