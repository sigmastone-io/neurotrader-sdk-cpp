// SPDX-FileCopyrightText: 2026 Sigmastone OÜ
// SPDX-License-Identifier: MPL-2.0

// Orders as an author writes them, and the records they become.

#include <chrono>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>

#include <doctest/doctest.h>

#include "neurotrader.hpp"

#include "convert.hpp"

namespace nt = neurotrader;
namespace tag = neurotrader::abi::tag;

namespace {

using nt::Decimal;
using nt::detail::text_of;

const Decimal one(1);

nt::Ticker btceur() {
  nt::Ticker ticker;
  ticker.id = nt::Id::parse("10000000-0000-4000-8000-000000000001");
  ticker.symbol = "BTCEUR";
  return ticker;
}

} // namespace

TEST_CASE("a market order is a submission with no prices") {
  const auto action = nt::buy(btceur(), Decimal("0.5"));
  const auto &record = action.record();
  CHECK(action.is_submission());
  CHECK(action.ticker() == btceur().id);
  CHECK(record.kind == tag::action_submit);
  CHECK(record.side == tag::side_buy);
  CHECK(record.order_type == tag::type_market);
  CHECK(text_of(record.quantity) == "0.5");
  CHECK(record.trigger_price == nt::abi::absent);
  CHECK(record.limit_price == nt::abi::absent);
  CHECK(record.time_in_force == tag::tif_gtc);
  CHECK(record.leverage == 1.0);
  CHECK(record.order_id == nt::abi::no_id);
}

TEST_CASE("each type of order carries the prices it has") {
  const auto limit = nt::sell(btceur(), one, nt::limit(Decimal("100.00"))).record();
  CHECK(limit.side == tag::side_sell);
  CHECK(limit.order_type == tag::type_limit);
  CHECK(text_of(limit.limit_price) == "100.00");
  CHECK(limit.trigger_price == nt::abi::absent);

  const auto stop = nt::buy(btceur(), one, nt::stop_limit(Decimal(90), Decimal(91))).record();
  CHECK(stop.order_type == tag::type_stop_limit);
  CHECK(text_of(stop.trigger_price) == "90");
  CHECK(text_of(stop.limit_price) == "91");

  CHECK(nt::buy(btceur(), one, nt::stop_market(Decimal(5))).record().order_type ==
        tag::type_stop_market);
  CHECK(nt::buy(btceur(), one, nt::take_profit(Decimal(5))).record().order_type ==
        tag::type_take_profit);
  CHECK(nt::buy(btceur(), one, nt::stop_loss(Decimal(5))).record().trigger_price ==
        nt::abi::Decimal{0, 5, 0, 0});
}

TEST_CASE("the options of an order reach its record") {
  const nt::Time until{std::chrono::microseconds(1'700'000'000'000'000)};
  const auto record = nt::buy(btceur(), one, nt::market(),
                              {.time_in_force = nt::good_till_date(until), .leverage = 3.0})
                          .record();
  CHECK(record.time_in_force == tag::tif_gtd);
  CHECK(record.tif_expiry_us == 1'700'000'000'000'000);
  CHECK(record.leverage == 3.0);
  CHECK(nt::buy(btceur(), one, nt::market(), {.time_in_force = nt::day()}).record().time_in_force ==
        tag::tif_day);
}

TEST_CASE("a cancellation and a close address an order") {
  const auto order = nt::Id::parse("20000000-0000-4000-8000-000000000002");
  const auto cancel = nt::cancel(order);
  CHECK_FALSE(cancel.is_submission());
  CHECK(cancel.record().kind == tag::action_cancel);
  CHECK(cancel.record().order_id == order.bytes());
  CHECK(cancel.record().quantity == nt::abi::Decimal{});
  CHECK(cancel.record().limit_price == nt::abi::absent);
  CHECK(cancel.record().leverage == 1.0);
  CHECK(nt::close(order).record().kind == tag::action_close);
}

TEST_CASE("an order that cannot be meant is refused where it is written") {
  const Decimal nan = std::numeric_limits<Decimal>::quiet_NaN();
  CHECK_THROWS_AS(nt::buy(btceur(), Decimal(0)), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), Decimal(-1)), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), nan), std::invalid_argument);
  CHECK_THROWS_AS(nt::limit(Decimal(0)), std::invalid_argument);
  CHECK_THROWS_AS(nt::stop_limit(one, nan), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), one, nt::market(), {.leverage = 0.5}), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), one, nt::OrderType{nt::OrderKind::limit, {}, {}}),
                  std::invalid_argument);
}

TEST_CASE("a double is not an amount until it is converted") {
  static_assert(!std::is_convertible_v<double, Decimal>);
  static_assert(!std::is_convertible_v<float, Decimal>);
}

TEST_CASE("an amount that does not fit is refused, and never rounded") {
  // 29 places, and 30 digits.
  CHECK_THROWS_AS(nt::buy(btceur(), Decimal(1, -29)), std::invalid_argument);
  CHECK_THROWS_AS(nt::buy(btceur(), Decimal(1) / Decimal(3)), std::invalid_argument);
  CHECK_THROWS_AS(nt::limit(Decimal(1, 29)), std::invalid_argument);
  // A sum fills up to 34 digits with zeros, which can be dropped.
  const auto record = nt::buy(btceur(), Decimal("50600.00") + Decimal("0.00000001")).record();
  CHECK(nt::detail::decimal_of(record.quantity) == Decimal("50600.00000001"));
}

TEST_CASE("what is left of an order, and its average price") {
  nt::Order order;
  order.quantity = Decimal("0.3");
  CHECK(order.remaining_quantity() == Decimal("0.3"));
  CHECK_FALSE(order.average_fill_price().has_value());
  // Three times 0.1 is 0.3, which it is not in doubles.
  order.filled_quantity = Decimal("0.1") + Decimal("0.1") + Decimal("0.1");
  order.filled_notional = Decimal("30.15");
  CHECK(order.filled_quantity == order.quantity);
  CHECK(order.remaining_quantity() == Decimal(0));
  CHECK(order.average_fill_price() == 30.15 / 0.3);
}

TEST_CASE("the totals of a balance, a loan and an execution are exact") {
  CHECK(nt::Holding{Decimal("0.1"), Decimal("0.2")}.total() == Decimal("0.3"));
  CHECK(nt::Liability{Decimal("100.00"), Decimal("0.00000001")}.total() == Decimal("100.00000001"));
  nt::Fill fill;
  fill.price = Decimal("50600.01");
  fill.quantity = Decimal("0.00029");
  CHECK(nt::to_string(fill.notional()) == "14.6740029");
}

TEST_CASE("the account says how much more it can borrow") {
  nt::Account account;
  account.equity = Decimal("1000.10");
  account.liabilities = Decimal("100");
  CHECK(account.borrowing_capacity(3.0) == Decimal(0));
  account.terms = nt::MarginTerms{.leverage_levels = {2.0, 2.5}};
  CHECK(account.terms->offers(1.0));
  CHECK_FALSE(account.terms->offers(3.0));
  CHECK(account.borrowing_capacity(2.5) == Decimal("1400.15"));
  CHECK(account.borrowing_capacity(2.0) == Decimal("900.10"));
  CHECK(account.borrowing_capacity(3.0) == Decimal(0));
  CHECK(account.borrowing_capacity(1.0) == Decimal(0));
  account.liabilities = Decimal("2000");
  CHECK(account.borrowing_capacity(2.0) == Decimal(0));
  account.equity = Decimal("-1");
  CHECK(account.borrowing_capacity(2.0) == Decimal(0));
}

TEST_CASE("orders of one group carry its id, and an order without one carries none") {
  nt::Random random(7);
  const nt::Id group = random.id();
  CHECK_FALSE(group.is_nil());
  // A random UUID by its marks, and the same one for the same seed.
  CHECK(group.to_string()[14] == '4');
  CHECK(std::string("89ab").find(group.to_string()[19]) != std::string::npos);
  CHECK(nt::Random(7).id() == group);
  CHECK(random.id() != group);

  const auto profit =
      nt::sell(btceur(), one, nt::take_profit(Decimal(120)), {.oco_group = group}).record();
  const auto loss =
      nt::sell(btceur(), one, nt::stop_loss(Decimal(90)), {.oco_group = group}).record();
  CHECK(nt::Id(profit.oco_group) == group);
  CHECK(profit.oco_group == loss.oco_group);
  CHECK(nt::buy(btceur(), one).record().oco_group == nt::abi::no_id);
}

TEST_CASE("an account answers what a decision asks of it") {
  const nt::Holding cash{.free = Decimal("10.5"), .frozen = Decimal(4)};
  CHECK(cash.covers(Decimal("10.5")));
  CHECK(cash.covers(Decimal(0)));
  CHECK_FALSE(cash.covers(Decimal("10.51")));
  CHECK_FALSE(cash.covers(Decimal(-1)));

  CHECK(nt::Liability{}.is_zero());
  CHECK_FALSE(nt::Liability{.borrowed = Decimal(0), .interest = Decimal("0.01")}.is_zero());

  nt::Account account;
  CHECK_FALSE(account.is_margin_account());
  CHECK(account.offers(1.0));
  CHECK_FALSE(account.offers(3.0));
  account.terms = nt::MarginTerms{.leverage_levels = {2.0, 3.0, 5.0}};
  CHECK(account.is_margin_account());
  CHECK(account.offers(3.0));
  CHECK_FALSE(account.offers(4.0));
  CHECK(account.terms->max_leverage() == 5.0);
  CHECK(nt::MarginTerms{}.max_leverage() == 1.0);
}
