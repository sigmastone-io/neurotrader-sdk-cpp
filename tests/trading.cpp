// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Orders as an author writes them, and the records they become.

#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

namespace nt = neurotrader;
namespace tag = neurotrader::abi::tag;

namespace {

nt::Ticker btceur() {
  nt::Ticker ticker;
  ticker.id = nt::Id::parse("10000000-0000-4000-8000-000000000001");
  ticker.symbol = "BTCEUR";
  return ticker;
}

} // namespace

TEST_CASE("a market order is a submission with no prices") {
  const auto action = nt::buy(btceur(), 0.5);
  const auto &record = action.record();
  CHECK(action.is_submission());
  CHECK(action.ticker() == btceur().id);
  CHECK(record.kind == tag::action_submit);
  CHECK(record.side == tag::side_buy);
  CHECK(record.order_type == tag::type_market);
  CHECK(record.quantity == 0.5);
  CHECK(std::isnan(record.trigger_price));
  CHECK(std::isnan(record.limit_price));
  CHECK(record.time_in_force == tag::tif_gtc);
  CHECK(record.leverage == 1.0);
  CHECK(record.order_id == nt::abi::no_id);
}

TEST_CASE("each type of order carries the prices it has") {
  const auto limit = nt::sell(btceur(), 1.0, nt::limit(100.0)).record();
  CHECK(limit.side == tag::side_sell);
  CHECK(limit.order_type == tag::type_limit);
  CHECK(limit.limit_price == 100.0);
  CHECK(std::isnan(limit.trigger_price));

  const auto stop = nt::buy(btceur(), 1.0, nt::stop_limit(90.0, 91.0)).record();
  CHECK(stop.order_type == tag::type_stop_limit);
  CHECK(stop.trigger_price == 90.0);
  CHECK(stop.limit_price == 91.0);

  CHECK(nt::buy(btceur(), 1.0, nt::stop_market(5.0)).record().order_type == tag::type_stop_market);
  CHECK(nt::buy(btceur(), 1.0, nt::take_profit(5.0)).record().order_type == tag::type_take_profit);
  CHECK(nt::buy(btceur(), 1.0, nt::stop_loss(5.0)).record().trigger_price == 5.0);
}

TEST_CASE("the options of an order reach its record") {
  const nt::Time until{std::chrono::microseconds(1'700'000'000'000'000)};
  const auto record = nt::buy(btceur(), 1.0, nt::market(),
                              {.time_in_force = nt::good_till_date(until), .leverage = 3.0})
                          .record();
  CHECK(record.time_in_force == tag::tif_gtd);
  CHECK(record.tif_expiry_us == 1'700'000'000'000'000);
  CHECK(record.leverage == 3.0);
  CHECK(nt::buy(btceur(), 1.0, nt::market(), {.time_in_force = nt::day()}).record().time_in_force ==
        tag::tif_day);
}

TEST_CASE("a cancellation and a close address an order") {
  const auto order = nt::Id::parse("20000000-0000-4000-8000-000000000002");
  const auto cancel = nt::cancel(order);
  CHECK_FALSE(cancel.is_submission());
  CHECK(cancel.record().kind == tag::action_cancel);
  CHECK(cancel.record().order_id == order.bytes());
  CHECK(nt::close(order).record().kind == tag::action_close);
}

TEST_CASE("an order that cannot be meant is refused where it is written") {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  CHECK_THROWS_AS(nt::buy(btceur(), 0.0), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), -1.0), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), nan), std::invalid_argument);
  CHECK_THROWS_AS(nt::limit(0.0), std::invalid_argument);
  CHECK_THROWS_AS(nt::stop_limit(1.0, nan), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), 1.0, nt::market(), {.leverage = 0.5}), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), 1.0, nt::OrderType{nt::OrderKind::limit, {}, {}}),
                  std::invalid_argument);
}
