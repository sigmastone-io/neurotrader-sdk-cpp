// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

#include "wire.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string_view>

#include "convert.hpp"
#include "neurotrader/id.hpp"
#include "shared.hpp"

namespace neurotrader::detail {

namespace {

const double nan = std::numeric_limits<double>::quiet_NaN();

// JSON has no NaN, so the engine writes null for one.
double number(const Json &value) { return value.is_null() ? nan : value.get<double>(); }

abi::Decimal amount(const Json &value) { return amount_of("an amount", decimal_from_json(value)); }

abi::Id id_of(const Json &value) { return Id::parse(value.get<std::string>()).bytes(); }

abi::Id optional_id(const Json &object, const char *field) {
  const auto found = object.find(field);
  if (found == object.end() || !found->is_string()) {
    return abi::no_id;
  }
  return id_of(*found);
}

std::int64_t time_of(const Json &value) {
  return time_from_text(value.get_ref<const std::string &>());
}

int digits(std::string_view text, std::size_t at, std::size_t count) {
  if (at + count > text.size()) {
    throw std::invalid_argument("a time is cut short");
  }
  int value = 0;
  for (std::size_t offset = 0; offset < count; ++offset) {
    const char digit = text[at + offset];
    if (digit < '0' || digit > '9') {
      throw std::invalid_argument("a time has a letter where a digit belongs");
    }
    value = value * 10 + (digit - '0');
  }
  return value;
}

std::uint8_t side_tag(const Json &value) {
  return value.get_ref<const std::string &>() == "sell" ? abi::tag::side_sell : abi::tag::side_buy;
}

std::uint8_t status_tag(const Json &value) {
  const auto &word = value.get_ref<const std::string &>();
  if (word == "open") {
    return abi::tag::status_open;
  }
  if (word == "triggered") {
    return abi::tag::status_triggered;
  }
  if (word == "partially_filled") {
    return abi::tag::status_partially_filled;
  }
  if (word == "filled") {
    return abi::tag::status_filled;
  }
  if (word == "canceled") {
    return abi::tag::status_canceled;
  }
  if (word == "rejected") {
    return abi::tag::status_rejected;
  }
  if (word == "expired") {
    return abi::tag::status_expired;
  }
  return abi::tag::status_pending;
}

abi::Candle candle_record(const std::string &ticker, const Json &wire) {
  abi::Candle record{};
  record.ticker = Id::parse(ticker).bytes();
  record.open_time_us = time_of(wire.at("open_time"));
  record.close_time_us = time_of(wire.at("close_time"));
  record.open = amount(wire.at("open"));
  record.high = amount(wire.at("high"));
  record.low = amount(wire.at("low"));
  record.close = amount(wire.at("close"));
  record.open_f64 = to_f64(decimal_of(record.open));
  record.high_f64 = to_f64(decimal_of(record.high));
  record.low_f64 = to_f64(decimal_of(record.low));
  record.close_f64 = to_f64(decimal_of(record.close));
  record.volume = number(wire.at("volume"));
  record.quote_asset_volume = number(wire.at("quote_asset_volume"));
  record.taker_buy_base_asset_volume = number(wire.at("taker_buy_base_asset_volume"));
  record.taker_buy_quote_asset_volume = number(wire.at("taker_buy_quote_asset_volume"));
  record.number_of_trades = wire.at("number_of_trades").get<std::uint64_t>();
  return record;
}

abi::OrderView order_record(const Json &wire) {
  abi::OrderView record{};
  record.id = id_of(wire.at("id"));
  record.parent = optional_id(wire, "parent_id");
  record.oco_group = optional_id(wire, "oco_group");
  record.ticker = id_of(wire.at("ticker"));
  record.side = side_tag(wire.at("side"));
  record.quantity = amount(wire.at("quantity"));
  record.status = status_tag(wire.at("status"));
  record.created_us = time_of(wire.at("created_at"));
  record.updated_us = time_of(wire.at("updated_at"));
  record.trigger_price = abi::absent;
  record.limit_price = abi::absent;

  const Json &order_type = wire.at("order_type");
  const auto &kind = order_type.at("type").get_ref<const std::string &>();
  if (kind == "limit") {
    record.order_type = abi::tag::type_limit;
    record.limit_price = amount(order_type.at("price"));
  } else if (kind == "stop_market") {
    record.order_type = abi::tag::type_stop_market;
    record.trigger_price = amount(order_type.at("stop_price"));
  } else if (kind == "stop_limit") {
    record.order_type = abi::tag::type_stop_limit;
    record.trigger_price = amount(order_type.at("stop_price"));
    record.limit_price = amount(order_type.at("limit_price"));
  } else if (kind == "take_profit") {
    record.order_type = abi::tag::type_take_profit;
    record.trigger_price = amount(order_type.at("trigger_price"));
  } else if (kind == "stop_loss") {
    record.order_type = abi::tag::type_stop_loss;
    record.trigger_price = amount(order_type.at("trigger_price"));
  } else {
    record.order_type = abi::tag::type_market;
  }

  const Json &time_in_force = wire.at("time_in_force");
  const auto &lasts = time_in_force.at("type").get_ref<const std::string &>();
  if (lasts == "immediate_or_cancel") {
    record.time_in_force = abi::tag::tif_ioc;
  } else if (lasts == "fill_or_kill") {
    record.time_in_force = abi::tag::tif_fok;
  } else if (lasts == "good_till_date") {
    record.time_in_force = abi::tag::tif_gtd;
    record.tif_expiry_us = time_of(time_in_force.at("until"));
  } else if (lasts == "day") {
    record.time_in_force = abi::tag::tif_day;
  } else {
    record.time_in_force = abi::tag::tif_gtc;
  }

  const Json &filled = wire.at("filled");
  record.filled_quantity = amount(filled.at("quantity"));
  record.filled_notional = amount(filled.at("notional"));
  record.fees = amount(filled.at("fees"));
  const auto leverage = wire.find("leverage");
  record.leverage = leverage != wire.end() && leverage->is_number() ? leverage->get<double>() : 1.0;
  return record;
}

Fill fill_from_json(const Json &wire) {
  Fill fill;
  fill.order_id = Id::parse(wire.at("order_id").get<std::string>());
  if (const auto parent = wire.find("parent_id"); parent != wire.end() && parent->is_string()) {
    fill.parent_id = Id::parse(parent->get<std::string>());
  }
  fill.ticker = Id::parse(wire.at("ticker").get<std::string>());
  fill.side = side_tag(wire.at("side")) == abi::tag::side_sell ? Side::sell : Side::buy;
  fill.price = decimal_from_json(wire.at("price"));
  fill.quantity = decimal_from_json(wire.at("quantity"));
  fill.fee = decimal_from_json(wire.at("fee"));
  fill.fee_asset = Id::parse(wire.at("fee_asset").get<std::string>());
  fill.time = Time(std::chrono::microseconds(time_of(wire.at("timestamp"))));
  return fill;
}

// The field of an object, or null where it is absent or null.
const Json *field(const Json &object, const char *name) {
  const auto found = object.find(name);
  return found == object.end() || found->is_null() ? nullptr : &*found;
}

void read_account(StepData &data, const Json &wire) {
  abi::Account record{};
  record.assets = amount(wire.at("assets"));
  record.liabilities = amount(wire.at("liabilities"));
  record.equity = amount(wire.at("equity"));
  const Json *level = field(wire, "margin_level");
  // Null when nothing is owed.
  record.margin_level =
      level != nullptr ? level->get<double>() : std::numeric_limits<double>::infinity();
  record.margin_call = wire.value("margin_call", false) ? 1 : 0;
  record.liquidated = wire.value("liquidated", false) ? 1 : 0;
  record.margin_call_level = nan;
  record.normal_level = nan;
  record.liquidation_level = nan;
  if (const Json *terms = field(wire, "terms")) {
    record.margin_account = 1;
    record.margin_call_level = number(terms->at("margin_call_level"));
    record.normal_level = number(terms->at("normal_level"));
    record.liquidation_level = number(terms->at("liquidation_level"));
    for (const auto &offered : terms->at("leverage_levels")) {
      if (record.level_count < abi::max_leverage_levels) {
        record.leverage_levels[record.level_count++] = number(offered);
      }
    }
  }
  if (const Json *settlement = field(wire, "settlement")) {
    record.has_settlement = 1;
    record.settled_cash = amount(settlement->at("settled"));
    record.unsettled_cash = amount(settlement->at("unsettled"));
  }
  if (const Json *owed = field(wire, "borrowings")) {
    for (const auto &[asset, liability] : owed->items()) {
      abi::Liability entry{};
      entry.asset = Id::parse(asset).bytes();
      entry.borrowed = amount(liability.at("borrowed"));
      entry.interest = amount(liability.at("interest"));
      data.liabilities.push_back(entry);
    }
    std::sort(data.liabilities.begin(), data.liabilities.end(),
              [](const auto &left, const auto &right) { return left.asset < right.asset; });
  }
  data.account = record;
}

} // namespace

std::int64_t time_from_text(const std::string &text) {
  if (text.size() < 20 || text[4] != '-' || text[7] != '-' ||
      (text[10] != 'T' && text[10] != 't') || text[13] != ':' || text[16] != ':') {
    throw std::invalid_argument("not a time: " + text);
  }
  using namespace std::chrono;
  const year_month_day date(std::chrono::year(digits(text, 0, 4)),
                            std::chrono::month(static_cast<unsigned>(digits(text, 5, 2))),
                            std::chrono::day(static_cast<unsigned>(digits(text, 8, 2))));
  if (!date.ok()) {
    throw std::invalid_argument("not a date: " + text);
  }
  std::int64_t micros =
      duration_cast<microseconds>(sys_days(date).time_since_epoch()).count() +
      (digits(text, 11, 2) * 3600LL + digits(text, 14, 2) * 60LL + digits(text, 17, 2)) * 1000000LL;
  std::size_t at = 19;
  if (text[at] == '.') {
    // What is finer than a microsecond is dropped.
    std::int64_t scale = 100000;
    for (++at; at < text.size() && text[at] >= '0' && text[at] <= '9'; ++at) {
      micros += (text[at] - '0') * scale;
      scale /= 10;
    }
  }
  if (at + 6 == text.size() && (text[at] == '+' || text[at] == '-') && text[at + 3] == ':') {
    const std::int64_t offset =
        (digits(text, at + 1, 2) * 3600LL + digits(text, at + 4, 2) * 60LL) * 1000000LL;
    return text[at] == '+' ? micros - offset : micros + offset;
  }
  if (at + 1 != text.size() || (text[at] != 'Z' && text[at] != 'z')) {
    throw std::invalid_argument("a time without a time zone: " + text);
  }
  return micros;
}

std::string time_to_text(std::int64_t microseconds) {
  using namespace std::chrono;
  const std::chrono::microseconds since(microseconds);
  const auto whole_days = floor<days>(since);
  const year_month_day date{sys_days(whole_days)};
  const std::int64_t rest = (since - whole_days).count();
  const std::int64_t seconds = rest / 1000000;
  char text[48];
  int length = std::snprintf(text, sizeof(text), "%04d-%02u-%02uT%02d:%02d:%02d",
                             static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                             static_cast<unsigned>(date.day()), static_cast<int>(seconds / 3600),
                             static_cast<int>(seconds / 60 % 60), static_cast<int>(seconds % 60));
  if (rest % 1000000 != 0) {
    length += std::snprintf(text + length, sizeof(text) - static_cast<std::size_t>(length), ".%06d",
                            static_cast<int>(rest % 1000000));
  }
  return std::string(text, static_cast<std::size_t>(length)) + "Z";
}

StepData::StepData(const Json &params) {
  if (const Json *wire = field(params, "candles")) {
    for (const auto &[ticker, candle] : wire->items()) {
      candles.push_back(candle_record(ticker, candle));
    }
  }
  // `Step` searches the candles and the holdings by id.
  std::sort(candles.begin(), candles.end(),
            [](const auto &left, const auto &right) { return left.ticker < right.ticker; });
  if (const Json *wire = field(params, "holdings")) {
    for (const auto &[asset, holding] : wire->items()) {
      abi::Holding record{};
      record.asset = Id::parse(asset).bytes();
      record.free = amount(holding.at("free"));
      record.frozen = amount(holding.at("frozen"));
      holdings.push_back(record);
    }
  }
  std::sort(holdings.begin(), holdings.end(),
            [](const auto &left, const auto &right) { return left.asset < right.asset; });
  if (const Json *wire = field(params, "open_orders")) {
    for (const auto &order : *wire) {
      orders.push_back(order_record(order));
    }
  }
  if (const Json *wire = field(params, "fills")) {
    for (const auto &fill : *wire) {
      fills.push_back(fill_from_json(fill));
    }
  }
  read_account(*this, params.at("account"));
  if (const Json *wire = field(params, "indicators")) {
    std::vector<std::string> columns;
    for (const auto &[column, value] : wire->items()) {
      columns.push_back(column);
      indicators.push_back(number(value));
    }
    series = SeriesIndex(std::move(columns));
  }
}

abi::StepRequest StepData::request() const noexcept {
  abi::StepRequest request;
  request.candles = candles;
  request.holdings = holdings;
  request.orders = orders;
  request.account = &account;
  request.liabilities = liabilities;
  request.indicators = indicators;
  return request;
}

Json action_to_json(const abi::Action &record) {
  if (record.kind == abi::tag::action_cancel) {
    return {{"type", "cancel_order"}, {"order_id", Id(record.order_id).to_string()}};
  }
  if (record.kind == abi::tag::action_close) {
    return {{"type", "close_order"}, {"order_id", Id(record.order_id).to_string()}};
  }
  Json order_type;
  switch (record.order_type) {
  case abi::tag::type_limit:
    order_type = {{"type", "limit"}, {"price", text_of(record.limit_price)}};
    break;
  case abi::tag::type_stop_market:
    order_type = {{"type", "stop_market"}, {"stop_price", text_of(record.trigger_price)}};
    break;
  case abi::tag::type_stop_limit:
    order_type = {{"type", "stop_limit"},
                  {"stop_price", text_of(record.trigger_price)},
                  {"limit_price", text_of(record.limit_price)}};
    break;
  case abi::tag::type_take_profit:
    order_type = {{"type", "take_profit"}, {"trigger_price", text_of(record.trigger_price)}};
    break;
  case abi::tag::type_stop_loss:
    order_type = {{"type", "stop_loss"}, {"trigger_price", text_of(record.trigger_price)}};
    break;
  default:
    order_type = {{"type", "market"}};
  }
  Json time_in_force;
  switch (record.time_in_force) {
  case abi::tag::tif_ioc:
    time_in_force = {{"type", "immediate_or_cancel"}};
    break;
  case abi::tag::tif_fok:
    time_in_force = {{"type", "fill_or_kill"}};
    break;
  case abi::tag::tif_gtd:
    time_in_force = {{"type", "good_till_date"}, {"until", time_to_text(record.tif_expiry_us)}};
    break;
  case abi::tag::tif_day:
    time_in_force = {{"type", "day"}};
    break;
  default:
    time_in_force = {{"type", "good_till_canceled"}};
  }
  if (record.oco_group != abi::no_id) {
    throw std::logic_error("step() returned an order in a group, which the protocol of a "
                           "standalone program cannot carry: build the algorithm as a plugin");
  }
  Json order = Json::object();
  order["ticker"] = Id(record.ticker).to_string();
  order["side"] = record.side == abi::tag::side_sell ? "sell" : "buy";
  order["order_type"] = std::move(order_type);
  order["quantity"] = text_of(record.quantity);
  order["time_in_force"] = std::move(time_in_force);
  // Absent is the spot level.
  if (record.leverage != 1.0) {
    order["leverage"] = record.leverage;
  }
  Json action = Json::object();
  action["type"] = "submit_order";
  action["order"] = std::move(order);
  return action;
}

} // namespace neurotrader::detail
