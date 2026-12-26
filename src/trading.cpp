// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/trading.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

#include "convert.hpp"
#include "exact.hpp"

namespace neurotrader {

namespace {

// An amount above zero, or an error on the author's own line. The engine refuses the same
// values, but there the message arrives in a log, one step later.
abi::Decimal positive(const char *name, const Decimal &value) {
  const auto amount = detail::amount_of(name, value);
  if (!detail::is_positive(amount)) {
    throw std::invalid_argument(std::string(name) + " must be above zero, not " +
                                detail::text_of(amount));
  }
  return amount;
}

Decimal checked(const char *name, const Decimal &value) {
  return detail::decimal_of(positive(name, value));
}

abi::Decimal price_of(const char *name, const std::optional<Decimal> &price) {
  if (!price) {
    throw std::invalid_argument(std::string("this type of order needs a ") + name);
  }
  return positive(name, *price);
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
  record.trigger_price = abi::absent;
  record.limit_price = abi::absent;
  record.leverage = 1.0;
  return record;
}

} // namespace

OrderType market() noexcept { return {}; }

OrderType limit(const Decimal &price) {
  return {OrderKind::limit, std::nullopt, checked("price", price)};
}

OrderType stop_market(const Decimal &stop_price) {
  return {OrderKind::stop_market, checked("stop_price", stop_price), std::nullopt};
}

OrderType stop_limit(const Decimal &stop_price, const Decimal &limit_price) {
  return {OrderKind::stop_limit, checked("stop_price", stop_price),
          checked("limit_price", limit_price)};
}

OrderType take_profit(const Decimal &trigger_price) {
  return {OrderKind::take_profit, checked("trigger_price", trigger_price), std::nullopt};
}

OrderType stop_loss(const Decimal &trigger_price) {
  return {OrderKind::stop_loss, checked("trigger_price", trigger_price), std::nullopt};
}

Decimal Order::remaining_quantity() const {
  const Decimal left = detail::subtract(quantity, filled_quantity);
  return left > Decimal(0) ? left : Decimal(0);
}

std::optional<double> Order::average_fill_price() const {
  if (filled_quantity > Decimal(0)) {
    return to_f64(filled_notional) / to_f64(filled_quantity);
  }
  return std::nullopt;
}

Decimal Fill::notional() const { return detail::multiply(price, quantity); }

Decimal Holding::total() const { return detail::add(free, frozen); }

bool Holding::covers(const Decimal &amount) const { return amount >= Decimal(0) && free >= amount; }

Decimal Liability::total() const { return detail::add(borrowed, interest); }

bool Liability::is_zero() const { return !(total() > Decimal(0)); }

bool MarginTerms::offers(double leverage) const noexcept {
  // The levels are copied and never calculated, so an exact comparison finds one.
  return leverage == 1.0 || std::find(leverage_levels.begin(), leverage_levels.end(), leverage) !=
                                leverage_levels.end();
}

double MarginTerms::max_leverage() const noexcept {
  double highest = 1.0;
  for (const double level : leverage_levels) {
    highest = std::max(highest, level);
  }
  return highest;
}

bool Account::offers(double leverage) const noexcept {
  return terms ? terms->offers(leverage) : leverage == 1.0;
}

Decimal Account::borrowing_capacity(double leverage) const {
  if (!terms || !terms->offers(leverage) || leverage <= 1.0 || equity <= Decimal(0)) {
    return Decimal(0);
  }
  const Decimal bound = detail::multiply(equity, detail::subtract(from_f64(leverage), Decimal(1)));
  const Decimal left = detail::subtract(bound, liabilities);
  return left > Decimal(0) ? left : Decimal(0);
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

Action submit(const Id &ticker, Side side, const Decimal &quantity, const OrderType &order_type,
              const OrderOptions &options) {
  abi::Action record{};
  record.kind = abi::tag::action_submit;
  record.ticker = ticker.bytes();
  record.side = side == Side::buy ? abi::tag::side_buy : abi::tag::side_sell;
  record.quantity = positive("quantity", quantity);
  record.order_type = tag_of(order_type.kind);
  record.trigger_price = has_trigger(order_type.kind)
                             ? price_of("trigger_price", order_type.trigger_price)
                             : abi::absent;
  record.limit_price =
      has_limit(order_type.kind) ? price_of("limit_price", order_type.limit_price) : abi::absent;
  record.time_in_force = tag_of(options.time_in_force.kind);
  if (options.time_in_force.kind == TimeInForceKind::good_till_date) {
    record.tif_expiry_us = options.time_in_force.until.time_since_epoch().count();
  }
  if (!std::isfinite(options.leverage) || options.leverage < 1.0) {
    throw std::invalid_argument("leverage must be a finite number of at least 1, not " +
                                std::to_string(options.leverage));
  }
  record.leverage = options.leverage;
  record.oco_group = options.oco_group.bytes();
  return Action(record);
}

Action cancel(const Id &order_id) noexcept {
  return Action(addressed(abi::tag::action_cancel, order_id));
}

Action close(const Id &order_id) noexcept {
  return Action(addressed(abi::tag::action_close, order_id));
}

} // namespace neurotrader
