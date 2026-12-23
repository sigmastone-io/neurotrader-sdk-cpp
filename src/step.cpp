// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "neurotrader/step.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>

#include "convert.hpp"

namespace neurotrader {

namespace detail {

namespace {

Time time_of(std::int64_t microseconds) noexcept {
  return Time(std::chrono::microseconds(microseconds));
}

std::optional<Id> optional_id(const abi::Id &bytes) noexcept {
  if (bytes == abi::no_id) {
    return std::nullopt;
  }
  return Id(bytes);
}

std::optional<Decimal> optional_price(const abi::Decimal &price) {
  if (price == abi::absent) {
    return std::nullopt;
  }
  return decimal_of(price, "price");
}

Side side_of(std::uint8_t tag) noexcept {
  return tag == abi::tag::side_sell ? Side::sell : Side::buy;
}

OrderKind kind_of(std::uint8_t tag) noexcept {
  switch (tag) {
  case abi::tag::type_limit:
    return OrderKind::limit;
  case abi::tag::type_stop_market:
    return OrderKind::stop_market;
  case abi::tag::type_stop_limit:
    return OrderKind::stop_limit;
  case abi::tag::type_take_profit:
    return OrderKind::take_profit;
  case abi::tag::type_stop_loss:
    return OrderKind::stop_loss;
  default:
    return OrderKind::market;
  }
}

OrderStatus status_of(std::uint8_t tag) noexcept {
  switch (tag) {
  case abi::tag::status_open:
    return OrderStatus::open;
  case abi::tag::status_triggered:
    return OrderStatus::triggered;
  case abi::tag::status_partially_filled:
    return OrderStatus::partially_filled;
  case abi::tag::status_filled:
    return OrderStatus::filled;
  case abi::tag::status_canceled:
    return OrderStatus::canceled;
  case abi::tag::status_rejected:
    return OrderStatus::rejected;
  case abi::tag::status_expired:
    return OrderStatus::expired;
  default:
    return OrderStatus::pending;
  }
}

TimeInForce time_in_force_of(std::uint8_t tag, std::int64_t expiry_us) noexcept {
  switch (tag) {
  case abi::tag::tif_ioc:
    return immediate_or_cancel();
  case abi::tag::tif_fok:
    return fill_or_kill();
  case abi::tag::tif_gtd:
    return good_till_date(time_of(expiry_us));
  case abi::tag::tif_day:
    return day();
  default:
    return good_till_canceled();
  }
}

} // namespace

void check_amounts(const abi::StepRequest &request) {
  for (const auto &record : request.candles) {
    candle_of(record);
  }
  for (const auto &record : request.holdings) {
    holding_of(record);
  }
  for (const auto &record : request.orders) {
    order_of(record);
  }
  account_of(request.account, request.liabilities);
}

Candle candle_of(const abi::Candle &record) {
  Candle candle;
  candle.open_time = time_of(record.open_time_us);
  candle.close_time = time_of(record.close_time_us);
  candle.open = decimal_of(record.open, "open of a candle");
  candle.high = decimal_of(record.high, "high of a candle");
  candle.low = decimal_of(record.low, "low of a candle");
  candle.close = decimal_of(record.close, "close of a candle");
  candle.open_f64 = record.open_f64;
  candle.high_f64 = record.high_f64;
  candle.low_f64 = record.low_f64;
  candle.close_f64 = record.close_f64;
  candle.volume = record.volume;
  candle.quote_asset_volume = record.quote_asset_volume;
  candle.number_of_trades = record.number_of_trades;
  candle.taker_buy_base_asset_volume = record.taker_buy_base_asset_volume;
  candle.taker_buy_quote_asset_volume = record.taker_buy_quote_asset_volume;
  return candle;
}

Holding holding_of(const abi::Holding &record) {
  return {decimal_of(record.free, "free balance"), decimal_of(record.frozen, "frozen balance")};
}

Order order_of(const abi::OrderView &record) {
  Order order;
  order.id = Id(record.id);
  order.parent_id = optional_id(record.parent);
  order.oco_group = optional_id(record.oco_group);
  order.ticker = Id(record.ticker);
  order.side = side_of(record.side);
  order.order_type = {kind_of(record.order_type), optional_price(record.trigger_price),
                      optional_price(record.limit_price)};
  const OrderKind kind = order.order_type.kind;
  const bool needs_trigger = kind != OrderKind::market && kind != OrderKind::limit;
  const bool needs_limit = kind == OrderKind::limit || kind == OrderKind::stop_limit;
  if ((needs_trigger && !order.order_type.trigger_price) ||
      (needs_limit && !order.order_type.limit_price)) {
    throw RecordError("the record of an order lacks a price that its type needs");
  }
  order.quantity = decimal_of(record.quantity, "quantity of an order");
  order.status = status_of(record.status);
  order.time_in_force = time_in_force_of(record.time_in_force, record.tif_expiry_us);
  order.created_at = time_of(record.created_us);
  order.updated_at = time_of(record.updated_us);
  order.filled_quantity = decimal_of(record.filled_quantity, "filled quantity");
  order.filled_notional = decimal_of(record.filled_notional, "filled notional");
  order.fees = decimal_of(record.fees, "fees of an order");
  order.leverage = std::isfinite(record.leverage) && record.leverage >= 1.0 ? record.leverage : 1.0;
  return order;
}

Fill fill_of(const abi::Fill &record) {
  Fill fill;
  fill.order_id = Id(record.order);
  fill.parent_id = optional_id(record.parent);
  fill.ticker = Id(record.ticker);
  fill.side = side_of(record.side);
  fill.price = decimal_of(record.price, "price of a fill");
  fill.quantity = decimal_of(record.quantity, "quantity of a fill");
  fill.fee = decimal_of(record.fee, "fee of a fill");
  fill.fee_asset = Id(record.fee_asset);
  fill.time = time_of(record.time_us);
  return fill;
}

Account account_of(const abi::Account *record, std::span<const abi::Liability> liabilities) {
  Account account;
  if (record == nullptr) {
    return account;
  }
  account.assets = decimal_of(record->assets, "assets");
  account.liabilities = decimal_of(record->liabilities, "liabilities");
  account.equity = decimal_of(record->equity, "equity");
  if (std::isfinite(record->margin_level)) {
    account.margin_level = record->margin_level;
  }
  account.margin_call = record->margin_call != 0;
  account.liquidated = record->liquidated != 0;
  account.borrowings.reserve(liabilities.size());
  for (const auto &liability : liabilities) {
    account.borrowings.emplace_back(Id(liability.asset),
                                    Liability{decimal_of(liability.borrowed, "borrowed amount"),
                                              decimal_of(liability.interest, "interest")});
  }
  if (record->margin_account != 0) {
    MarginTerms terms;
    const std::size_t count = std::min<std::size_t>(record->level_count, abi::max_leverage_levels);
    terms.leverage_levels.assign(record->leverage_levels.begin(),
                                 record->leverage_levels.begin() +
                                     static_cast<std::ptrdiff_t>(count));
    terms.margin_call_level = record->margin_call_level;
    terms.normal_level = record->normal_level;
    terms.liquidation_level = record->liquidation_level;
    account.terms = std::move(terms);
  }
  if (record->has_settlement != 0) {
    account.settlement = Settlement{decimal_of(record->settled_cash, "settled cash"),
                                    decimal_of(record->unsettled_cash, "unsettled cash")};
  }
  return account;
}

} // namespace detail

SeriesIndex::SeriesIndex(std::vector<std::string> columns) : columns_(std::move(columns)) {
  sorted_.reserve(columns_.size());
  for (std::size_t position = 0; position < columns_.size(); ++position) {
    sorted_.emplace_back(columns_[position], position);
  }
  std::sort(sorted_.begin(), sorted_.end());
}

std::optional<std::size_t> SeriesIndex::position(std::string_view column) const noexcept {
  const auto found = std::lower_bound(sorted_.begin(), sorted_.end(), column,
                                      [](const std::pair<std::string, std::size_t> &entry,
                                         std::string_view wanted) { return entry.first < wanted; });
  if (found != sorted_.end() && found->first == column) {
    return found->second;
  }
  return std::nullopt;
}

std::optional<Candle> Step::candle(const Id &ticker) const {
  // Sorted by ticker id, by contract.
  const auto candles = parts_.request.candles;
  const auto found = std::lower_bound(
      candles.begin(), candles.end(), ticker.bytes(),
      [](const abi::Candle &record, const abi::Id &wanted) { return record.ticker < wanted; });
  if (found != candles.end() && found->ticker == ticker.bytes()) {
    return detail::candle_of(*found);
  }
  return std::nullopt;
}

Holding Step::holding(const Id &asset) const {
  // Sorted by asset id, by contract.
  const auto holdings = parts_.request.holdings;
  const auto found = std::lower_bound(
      holdings.begin(), holdings.end(), asset.bytes(),
      [](const abi::Holding &record, const abi::Id &wanted) { return record.asset < wanted; });
  if (found != holdings.end() && found->asset == asset.bytes()) {
    return detail::holding_of(*found);
  }
  return {};
}

const std::vector<Order> &Step::open_orders() const {
  if (!orders_) {
    std::vector<Order> orders;
    orders.reserve(parts_.request.orders.size());
    for (const auto &record : parts_.request.orders) {
      orders.push_back(detail::order_of(record));
    }
    orders_ = std::move(orders);
  }
  return *orders_;
}

const Account &Step::account() const {
  if (!account_) {
    account_ = detail::account_of(parts_.request.account, parts_.request.liabilities);
  }
  return *account_;
}

std::optional<double> Step::indicator(std::string_view name) const {
  const auto position =
      parts_.series != nullptr ? parts_.series->position(name) : std::optional<std::size_t>();
  if (!position || *position >= parts_.request.indicators.size()) {
    std::string known;
    if (parts_.series != nullptr) {
      for (const auto &column : parts_.series->columns()) {
        known += (known.empty() ? "" : ", ") + column;
      }
    }
    throw std::out_of_range(
        "no indicator series is called \"" + std::string(name) +
        "\"; there are: " + (known.empty() ? "none, since indicators() declares nothing" : known));
  }
  const double value = parts_.request.indicators[*position];
  if (std::isnan(value)) {
    return std::nullopt;
  }
  return value;
}

std::optional<double> Step::indicator(std::string_view name, const Ticker &ticker) const {
  return indicator(std::string(name) + "@" + ticker.symbol);
}

} // namespace neurotrader
